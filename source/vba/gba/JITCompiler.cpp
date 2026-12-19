/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * JITCompiler.cpp
 *
 * The THUMB trace compiler. JITCompileThumbTrace() is the single entry
 * point: given a starting GBA PC, it walks THUMB instructions one at a
 * time, matching each against the currently-supported opcode formats
 * (LSL/LSR/ASR, ADD/SUB, MOV/CMP/ADD/SUB imm8, CMP, high-register ops,
 * BX, PC-relative load, guarded word/byte/halfword load-store, SP-relative
 * load/store, PUSH/POP, LDMIA/STMIA, conditional branch, and BL), emitting
 * native PowerPC directly into the JIT arena for anything it recognizes
 * and bailing to the C++ interpreter (silently, cheaply, never guessing)
 * for anything it doesn't.
 *
 * Three pieces of block-local state are threaded through the whole
 * compile pass via lambdas closing over local variables:
 *   - Lazy GBA register cache (regCache[15]) — faults GBA R0-R14 into the
 *     R15-R28 host pool on first read, spills dirty ones back to memory
 *     only when evicted or at block exit (see EnsureFlagsLoaded-style
 *     helpers and FindOrAllocateHostReg).
 *   - Packed lazy condition flags (PPC_REG_FLAGS / R6) — N/Z/C/V faulted
 *     in as a group on first touch, flushed as a group when dirty.
 *   - Deferred bailouts — guard failures (bad bank, null page, SMC hit,
 *     unsupported dynamic target, etc.) emit only a branch at the guard
 *     site. Because we eagerly flush all dirty cache state *before* 
 *     emitting the guard, the actual landing-pad code generated in the 
 *     second pass doesn't need to restore or flush any state—it just
 *     syncs prefetch, updates the runtime metadata, and cleanly exits.
 *
 * Also handles: inline hardware prefetch-buffer modeling (EmitPrefetchSync /
 * EmitPrefetchDataWait, approximating the interpreter's stateful
 * busPrefetchCount accounting at compile time), the self-modifying block-
 * chaining exit sequence (every block branches into JITCache's shared
 * linker stub instead of returning to C++), SMC guard emission/registration,
 * and final arena bookkeeping (rewinding unused reserved words, D-Cache
 * flush + I-Cache invalidate on the freshly emitted block before it's ever
 * executed).
 ***************************************************************************/

#include "JIT.h"
#include "GBAinline.h"
#include "GBAcpu.h"

// The trace compiler emits PowerPC code: it only exists in builds that can run the JIT
#if VBA_JIT

#define MAX_WORDS 3072
// How far past cpuNextEvent a block is allowed to run. IRQ-latency-sensitive
// code tolerated ~150 extra cycles in testing; each extra yield costs a full trampoline
// round trip, so don't make this tiny.
#define JIT_EVENT_TOLERANCE 128
#define MAX_BAILOUTS 256
#define MAX_BAILOUT_STUB_WORDS 20   // Bumped for prefetch sync + metadata bounds
#define EPILOGUE_RESERVE_WORDS 64   // Heavy prefetch sync + full lazy register/flag flushes + quota guard stubs
#define MAX_SMC_BAILOUTS 32
#define MAX_SMC_BAILOUT_STUB_WORDS 20 // Max words per SMC bailout

// STATIC TIMING MACROS
// Prevents the JIT compiler from mutating the busPrefetchCount state during trace compilation.
#define STATIC_CODE_TICKS_SEQ16(addr) memoryWaitSeq[((addr) >> 24) & 15]
#define STATIC_CODE_TICKS_16(addr)    memoryWait[((addr) >> 24) & 15]
#define STATIC_DATA_TICKS_32(addr)    memoryWait32[((addr) >> 24) & 15]
#define STATIC_DATA_TICKS_16(addr)    memoryWait[((addr) >> 24) & 15]

// --- LAZY FLAG TRACKER STATE ---
// N/Z/C/V now live packed together in one dedicated register (PPC_REG_FLAGS, see
// JITPPCEmitter.h) instead of one dedicated register apiece, so there's a single
// loaded/dirty pair for the whole packed word rather than four independent ones.
// FLAG_N..FLAG_V double as both the memory-word offset (flags[i], i*4 bytes) into the
// interpreter's flags array AND the packed bit index within PPC_REG_FLAGS (FLAG_BIT_N..
// FLAG_BIT_V in the header) -- the two numbering schemes were chosen to coincide so
// there's exactly one set of names to keep track of.
#define FLAG_N 0
#define FLAG_Z 1
#define FLAG_C 2
#define FLAG_V 3

bool flagsLoaded; // Has PPC_REG_FLAGS been populated (from memory) yet this block?
bool flagsDirty;  // Does PPC_REG_FLAGS hold changes not yet flushed back to memory?

// --- LAZY REGISTER TRACKER STATE ---
struct RegisterState {
	bool allocated;
	bool dirty;
	u8 hostReg;
	u32 age; // Monotonic counter for LRU eviction
} regCache[15];

// --- DEFERRED BAILOUT ARCHITECTURE ---
enum BailoutCond { COND_BEQ, COND_BNE, COND_BGE, COND_BLT, COND_BLE };

struct DeferredBailout {
	u32* branchPtr;
	BailoutCond cond;
	u32 pc;
	u32 cycles;
	u32 instructions;
};

struct SMCBailoutPatch {
	u32* branchLocation;
	u32  pc;
	u32  eaReg;
	u32  instructions;
	u32  cycles;
};

BasicBlock* JITCompileThumbTrace(u32 startPC, JITCache& cache) {
	JITWriteScope scope;
	PROFILER_INC(codegenScopesCompile);

	DeferredBailout bailouts[MAX_BAILOUTS];
	u32 bailoutCount = 0;
	SMCBailoutPatch smcBailoutList[MAX_SMC_BAILOUTS];
	u32 smcBailoutCount = 0;

	u32 arenaOffsetStart = 0;
	u32* emitPtr = nullptr;
	u32* blockStart = nullptr;
	u32* quotaGuard = nullptr;
	u32* quotaCmp = nullptr;          // prologue CMPWI, immediate patched at block end
	u32  blockCostEstimate = 0;       // compile-time upper-ish bound on cycles this block can consume
	bool arenaAllocated = false;

	u32 currentPC = startPC;
	u32 instrCount = 0;
	u32 chunkStartPC = startPC;
	u32 chunkInstrCount = 0;
	u32 chunkStaticCycles = 0;
	bool endBlock = false;
	bool blockTerminatedEarly = false; // Tracks if a hard exit was natively emitted

	// Initialize packed-flags tracking: nothing loaded into PPC_REG_FLAGS yet this block.
	flagsLoaded = false;
	flagsDirty = false;

	// Initialize all GBA R0-R14 as unallocated (with 0 age)
	u32 allocatedHostRegsMask = 0; // Live bitmask tracking allocated PPC registers (R15–R28)
	for (int i = 0; i < 15; i++) regCache[i] = {false, false, 0, 0};

	u32 currentAge = 0; // Tracks register access sequence for LRU spilling

	auto RegisterBailout = [&](u32* bPtr, BailoutCond cond, u32 bPC, u32 bCycles) {
		if (bailoutCount >= MAX_BAILOUTS) { // Buffer overflow safety
			// Patch the uninitialized hole with a trap to prevent the CPU from executing random memory
			*bPtr = 0x7FE00008; // PPC 'trap' instruction
			endBlock = true;
			return;
		}
		bailouts[bailoutCount].branchPtr = bPtr;
		bailouts[bailoutCount].cond = cond;
		bailouts[bailoutCount].pc = bPC;
		bailouts[bailoutCount].cycles = bCycles;
		bailouts[bailoutCount].instructions = instrCount;
		bailoutCount++;
	};

	// Lazy load: Stack frame offset 84(r1) securely holds the flags array pointer.
	// Faults all four discrete guest-flag words into PPC_REG_FLAGS's packed bits, once
	// per block, on the first instruction that actually touches any flag. Every flag
	// after that point is a pure register op against PPC_REG_FLAGS -- no further memory
	// traffic until the block flushes.
	auto EnsureFlagsLoaded = [&](u32*& ptr) {
		if (flagsLoaded) return;
		*ptr++ = PPC_LWZ(PPC_R9, 1, 84); // R9 = Base pointer
		for (int i = 0; i < 4; i++) {
			*ptr++ = PPC_LWZ(PPC_R8, PPC_R9, i * 4); // R8 = Flag Value
			*ptr++ = PPC_MERGE_FLAG_BIT(i, PPC_R8, 0);
		}
		flagsLoaded = true;
	};

	// Central choke point for every flag WRITE in the emitter: guarantees the packed
	// register holds valid prior state for the flags this instruction *doesn't* touch
	// (via EnsureFlagsLoaded), merges the newly computed bit in, and marks the whole
	// register dirty. Nothing else in this file should touch PPC_REG_FLAGS's write side
	// directly -- keeping it all funneled through here is what keeps the bit-position
	// math in exactly one place (the header macros) instead of scattered per call site.
	auto EmitFlagBit = [&](u8 targetBit, u32 srcReg, u8 sh) {
		EnsureFlagsLoaded(emitPtr);
		*emitPtr++ = PPC_MERGE_FLAG_BIT(targetBit, srcReg, sh);
		flagsDirty = true;
	};

	// Same, but for a flag whose value is already known at JIT-compile time (e.g. THUMB
	// MOV #imm's N, which is always 0, or its Z, which is `imm == 0`) -- skips computing
	// anything on the guest side entirely.
	auto EmitFlagConstant = [&](u8 targetBit, bool value) {
		EnsureFlagsLoaded(emitPtr);
		// Explicitly load 0 or 1 into our safe R8 scratch register
		*emitPtr++ = PPC_LI(PPC_R8, value ? 1 : 0);
		*emitPtr++ = PPC_MERGE_FLAG_BIT(targetBit, PPC_R8, 0);
		flagsDirty = true;
	};

	// Reads a single flag out as a plain 0/1 value in `dstReg`, for branch tests (CMPWI
	// against zero) or arithmetic use (the ADC/SBC carry-in trick). Callers that need
	// more than one flag concurrently (composite Bcc conditions) must pass distinct
	// dstReg scratch registers -- see the Format 16 handler below.
	auto ReadFlag = [&](u8 flagIdx, u32*& ptr, u32 dstReg) -> u8 {
		EnsureFlagsLoaded(ptr);
		*ptr++ = PPC_EXTRACT_FLAG_BIT(dstReg, flagIdx);
		return dstReg;
	};

	// Unpacks all four flags back out to their discrete memory words. Since the packed
	// register no longer tracks which individual flag changed (only whether the whole
	// word is dirty), a flush always re-serializes all four -- correct either way, just
	// occasionally a few more STWs than the old fine-grained-per-flag scheme; a small,
	// well-contained price for freeing three whole GPRs.
	auto EmitFlagUnpack = [&](u32*& ptr) {
		*ptr++ = PPC_LWZ(PPC_R9, 1, 84); // R9 = Base pointer
		for (int i = 0; i < 4; i++) {
			*ptr++ = PPC_EXTRACT_FLAG_BIT(PPC_R8, i); // R8 = Flag Value
			*ptr++ = PPC_STW(PPC_R8, PPC_R9, i * 4);
		}
	};

	auto FlushDirtyFlags = [&](u32*& ptr) {
		if (!flagsDirty) return;
		EmitFlagUnpack(ptr);
		flagsDirty = false;
	};

	// Identical emission to FlushDirtyFlags, but -- like EmitDirtyRegisterFlush -- leaves
	// the dirty bookkeeping untouched. Used on the taken side of a conditional branch,
	// where the compiler must keep compiling the not-taken fallthrough afterward with
	// its cache state (here: "flags are still dirty and will need flushing again at
	// whatever exit that fallthrough eventually takes") unchanged.
	auto EmitDirtyFlagFlush = [&](u32*& ptr) {
		if (!flagsDirty) return;
		EmitFlagUnpack(ptr);
	};

	// N = sign bit of sourceReg; Z = (sourceReg == 0). Both are the exact same
	// rlwinm/cntlzw idioms the emitter always used to compute these flags -- the only
	// change is that the final bit lands in PPC_REG_FLAGS via EmitFlagBit instead of a
	// dedicated register, so the instruction count is unchanged for N, and unchanged
	// for Z's cntlzw step (the cntlzw result still needs a real scratch register --
	// PPC_R8 -- before its top bit can be folded in).
	auto EmitNZFlags = [&](u32 sourceReg) {
		EmitFlagBit(FLAG_N, sourceReg, 1);
		*emitPtr++ = PPC_CNTLZW(PPC_R8, sourceReg);
		EmitFlagBit(FLAG_Z, PPC_R8, 27);
	};

	auto EmitCVFlagsFromXER = [&](u32 scratchReg) {
		*emitPtr++ = PPC_MFXER(scratchReg);
		EmitFlagBit(FLAG_C, scratchReg, 3);
		EmitFlagBit(FLAG_V, scratchReg, 2);
	};

	// True O(1) Host Register Allocator with persistent bitmask tracking
	auto FindOrAllocateHostReg = [&](u8 gbaReg, u32*& ptr, bool loadFromMem, u32& lockedMask) -> u8 {
		if (gbaReg == 15) return 29; // GBA R15 (PC) is hardwired to host PPC_R29

		if (regCache[gbaReg].allocated) {
			regCache[gbaReg].age = ++currentAge; // Update LRU age on Cache Hit
			lockedMask |= (1 << regCache[gbaReg].hostReg);
			return regCache[gbaReg].hostReg;
		}

		// O(1) Mask Construction: Combine live global allocations with instruction-locked registers
		u32 inUseMask = allocatedHostRegsMask | lockedMask;

		// PPC host registers R15 to R28 -> Bits 15 to 28 (0x1FFF8000)
		u32 freeMask = (~inUseMask) & 0x1FFF8000;
		u8 freeReg = 0;

		if (freeMask != 0) {
			freeReg = 31 - __builtin_clz(freeMask); // O(1) hardware count leading zeros
		} else {
			// LRU Register Spilling Protocol
			u32 oldestAge = 0xFFFFFFFF;
			int spillTarget = -1;

			// Scan for the Least Recently Used register not locked by the current instruction
			for (int i = 0; i < 15; i++) {
				if (regCache[i].allocated && ((lockedMask & (1 << regCache[i].hostReg)) == 0) && regCache[i].age < oldestAge) {
					oldestAge = regCache[i].age;
					spillTarget = i;
				}
			}

			// Evict the LRU register to GBA CPU state in RAM
			if (regCache[spillTarget].dirty) {
				*ptr++ = PPC_STW(regCache[spillTarget].hostReg, 14, spillTarget * 4);
			}
			regCache[spillTarget].allocated = false;
			regCache[spillTarget].dirty = false;

			// EVICTION: Remove host register from live mask
			allocatedHostRegsMask &= ~(1 << regCache[spillTarget].hostReg);
			freeReg = regCache[spillTarget].hostReg;
		}

		// Claim the free (or freshly evicted) host register
		regCache[gbaReg].allocated = true;
		regCache[gbaReg].dirty = false;
		regCache[gbaReg].hostReg = freeReg;
		regCache[gbaReg].age = ++currentAge;

		// ALLOCATION: Mark host register as live in persistent mask & lock for current instruction
		allocatedHostRegsMask |= (1 << freeReg);
		lockedMask |= (1 << freeReg);

		if (loadFromMem) *ptr++ = PPC_LWZ(freeReg, 14, gbaReg * 4);

		return freeReg;
	};

	// Wrappers for explicit Intent
	auto ReadGBAReg = [&](u8 gbaReg, u32*& ptr, u32& lockedMask) -> u8 {
		return FindOrAllocateHostReg(gbaReg, ptr, true, lockedMask);
	};

	auto WriteGBAReg = [&](u8 gbaReg, u32*& ptr, bool fullOverwrite, u32& lockedMask) -> u8 {
		// If it's a complete 32-bit overwrite (like MOV), skip the LWZ memory fetch!
		u8 hReg = FindOrAllocateHostReg(gbaReg, ptr, !fullOverwrite, lockedMask);
		if (gbaReg < 15) regCache[gbaReg].dirty = true;
		return hReg;
	};

	// Global Flush Protocol
	auto FlushDirtyRegisters = [&](u32*& ptr) {
		for (int i = 0; i < 15; i++) {
			if (regCache[i].allocated && regCache[i].dirty) {
				*ptr++ = PPC_STW(regCache[i].hostReg, 14, i * 4);
				regCache[i].dirty = false; // Mark clean to prevent double-stores on branching
			}
		}
	};

	// Universal Eager Flush - Clears dirty flags so following guard-check bailouts have no state burden.
	auto EmitEagerStateFlush = [&]() {
		FlushDirtyFlags(emitPtr);
		FlushDirtyRegisters(emitPtr);
	};

	// Global Flush Protocol (State-Preserving for local conditional branches)
	auto EmitDirtyRegisterFlush = [&](u32*& ptr) {
		for (int i = 0; i < 15; i++) {
			if (regCache[i].allocated && regCache[i].dirty) {
				*ptr++ = PPC_STW(regCache[i].hostReg, 14, i * 4);
			}
		}
	};

	// Emit an SMC page-flag guard check for memory write operations
	auto EmitSMCWriteCheck = [&](u32 checkReg, u32 reportReg) {
		// 1. Extract Bank from checkReg into R8: R8 = (checkReg >> 24) & 15
		// Rotate left 8 puts bits 4-7 into 28-31, masking isolates the bank perfectly.
		*emitPtr++ = PPC_RLWINM(PPC_R8, checkReg, 8, 28, 31);

		// 2. Fetch Mask for checkBank into R9
		*emitPtr++ = PPC_RLWINM(PPC_R9, PPC_R8, 2, 0, 29);     // R9 = checkBank * 4
		*emitPtr++ = PPC_ADDI(PPC_R9, PPC_R9, 1024);           // Offset to readMasks (256 * 4)
		*emitPtr++ = PPC_LWZX(PPC_R9, PPC_R30_TABLE, PPC_R9);  // R9 = checkMask

		// 3. Canonicalize checkReg EA into R9: R9 = (checkReg & checkMask)
		*emitPtr++ = PPC_AND(PPC_R9, checkReg, PPC_R9);

		// 4. Insert checkBank into high 8 bits of R9: R9 = (checkBank << 24) | maskedOffset
		// checkReg natively has the bank in bits 0-7, so we insert them directly.
		*emitPtr++ = PPC_RLWIMI(PPC_R9, checkReg, 0, 0, 7);

		// 5. Extract 1KB Page Index (R9 >> 10) preserving full 22-bit page index space
		*emitPtr++ = PPC_RLWINM(PPC_R9, PPC_R9, 22, 10, 31);

		// 6. Load smcPageFlags base pointer into R8
		*emitPtr++ = PPC_LIS(PPC_R8, ((u32)cache.smcPageFlags) >> 16);
		*emitPtr++ = PPC_ORI(PPC_R8, PPC_R8, ((u32)cache.smcPageFlags) & 0xFFFF);

		// 7. Load the SMC flag byte
		*emitPtr++ = PPC_LBZX(PPC_R9, PPC_R8, PPC_R9); // R9 = cache.smcPageFlags[pageIndex]

		// 8. Check if flag != 0
		*emitPtr++ = PPC_CMPWI(0, PPC_R9, 0);
		u32* branchSMC = emitPtr++;

		if (smcBailoutCount < MAX_SMC_BAILOUTS) {
			*branchSMC = PPC_BNE(0);
			smcBailoutList[smcBailoutCount++] = {branchSMC, currentPC, reportReg, instrCount, chunkStaticCycles};
		} else {
			*branchSMC = 0x7FE00008; // Trap on buffer overflow
			endBlock = true;
		}
	};

	auto EmitResultMetadata = [&](u32*& ptr, u32 count, u32 bailedOut, u32 smcHit = 0) {
		*ptr++ = PPC_LWZ(PPC_R10, 1, 88);			// Load outResult ptr
		*ptr++ = PPC_LWZ(PPC_R11, PPC_R10, 8);		// Load outResult->instructions
		*ptr++ = PPC_ADDI(PPC_R11, PPC_R11, count);	// Accumulate count
		*ptr++ = PPC_STW(PPC_R11, PPC_R10, 8);		// Store instructions
		*ptr++ = PPC_LI(PPC_R11, bailedOut);		// Set bailedOut boolean
		*ptr++ = PPC_STW(PPC_R11, PPC_R10, 12);		// Store bailedOut
		*ptr++ = PPC_LI(PPC_R11, smcHit);			// Set smcHit boolean
		*ptr++ = PPC_STW(PPC_R11, PPC_R10, 16);     // Store smcHit
	};

	// Lazily claims arena space (and emits the prologue) the FIRST time we're
	// actually about to commit real code -- not up front. Walking cold/unsupported
	// code costs a couple of branches and nothing else: no allocate(), no rewind(),
	// no arena traffic, no registerBlock spam beyond the one at the end.
	auto EnsureArenaAllocated = [&]() {
		if (arenaAllocated) return;
		arenaAllocated = true;

		arenaOffsetStart = cache.getArenaOffset();
		emitPtr = cache.allocateJITMemory(MAX_WORDS * sizeof(u32));
		blockStart = emitPtr;

		// EVENT QUOTA SHIELD
		// R3 = (cycles elapsed) - (budget until cpuNextEvent), so it is negative while
		// budget remains. Immediate is patched to -bound once the block is fully compiled.
		quotaCmp = emitPtr;
		*emitPtr++ = PPC_CMPWI(0, PPC_R3, 0);
		quotaGuard = emitPtr;
		*emitPtr++ = PPC_BGE(0);
	};

	// Resets chunk-level cycle/prefetch tracking to start counting fresh *after* the
	// instruction currently being compiled. chunkStartPC below is set to currentPC+2,
	// i.e. one instruction past this one -- but the generic `chunkInstrCount++` at the
	// bottom of the main loop still fires for THIS instruction regardless (it doesn't
	// know a reset just happened here), so left alone the resetting instruction's own
	// slot gets double-counted: once as its own emitted cost, and again as "1 more
	// sequential fetch" credited to EmitPrefetchSync's recharge math at the next chunk
	// boundary. That phantom credit re-primes R5 with hits that were never actually
	// fetched -- which is exactly what corrupts busPrefetchCount after resets that are
	// supposed to zero it (PC-relative loads, POP-with-PC). Pre-biasing to (u32)-1 means
	// the bottom-of-loop increment brings the count back to a true 0, so the next
	// chunk's instruction count starts counting only from chunkStartPC forward.
	auto ResetChunkTracking = [&](u32 pc) {
	    chunkInstrCount = (u32)-1;
	    chunkStaticCycles = 0;
	    chunkStartPC = pc + 2;
	};

	// Every static cycle cost goes through here so the block-wide total is known.
	auto AddCost = [&](u32 c) { chunkStaticCycles += c; blockCostEstimate += c; };

	auto EmitPrefetchSync = [&](u32*& ptr, u32 cInstrCount, u32 cStaticCost, u32 pc) {
		if (cInstrCount == 0) {
			if (cStaticCost > 0) *ptr++ = PPC_ADDI(PPC_R3, PPC_R3, cStaticCost);
			return;
		}

		u32 bank = (pc >> 24) & 15;
		u32 seqCost = memoryWaitSeq[bank];
		if (seqCost == 0) seqCost = 1; // Fallback safety

		if (cStaticCost > 0) *ptr++ = PPC_ADDI(PPC_R3, PPC_R3, cStaticCost);

		// Only ROM banks have utilized prefetch buffers
		if (bank >= 0x08 && bank <= 0x0D) {
			// 1. Calculate available prefetch hits: C = 31 - cntlzw((R5 & 0xFF) + 1)
			*ptr++ = PPC_RLWINM(PPC_R11, PPC_R5, 0, 24, 31);
			*ptr++ = PPC_ADDI(PPC_R11, PPC_R11, 1);
			*ptr++ = PPC_CNTLZW(PPC_R11, PPC_R11);
			*ptr++ = PPC_LI(PPC_R10, 31);
			*ptr++ = PPC_SUBF(PPC_R11, PPC_R11, PPC_R10);

			// 2. Clamp hits to instructions executed: H = min(C, instrCount)
			*ptr++ = PPC_CMPWI(0, PPC_R11, cInstrCount);
			*ptr++ = PPC_BLE(8); // If C <= instrCount, skip the override clamp
			*ptr++ = PPC_LI(PPC_R11, cInstrCount);

			// 3. Subtract H * seqCost from R3
			// GBATEK: A prefetch hit costs 0 bus cycles. The static base cost already prepays S + 1.
			// Therefore, we must refund the entire seqCost (S) per hit.
			if (seqCost == 1) {
				// H * 1 (R11 holds H)
				*ptr++ = PPC_SUBF(PPC_R3, PPC_R11, PPC_R3);
			} else {
				// General case: H * seqCost
				*ptr++ = PPC_MULLI(PPC_R10, PPC_R11, seqCost);
				*ptr++ = PPC_SUBF(PPC_R3, PPC_R10, PPC_R3);
			}

			// 4. Consume hits from the prefetch buffer: R5 >>= H
			*ptr++ = PPC_RLWINM(PPC_R10, PPC_R5, 0, 0, 23); // Preserve upper bits
			*ptr++ = PPC_RLWINM(PPC_R5, PPC_R5, 0, 24, 31);
			*ptr++ = PPC_SRW(PPC_R5, PPC_R5, PPC_R11);
			*ptr++ = PPC_OR(PPC_R5, PPC_R5, PPC_R10);
		} else {
			// Zero out prefetch buffer state for non-ROM trace executions
			*ptr++ = PPC_LI(PPC_R5, 0);
		}
	};

	auto EmitPrefetchDataWait = [&](u32*& ptr, u32 bankReg, u32 dataWaitStateReg, u32 busPrefetchReg, u32 scratchReg, u32 pc, u32 transferCount) {
		u32 execBank = (pc >> 24) & 15;
		// The hardware prefetcher only runs if the CPU is executing from ROM
		if (execBank < 0x08 || execBank > 0x0D) {
			*ptr++ = PPC_LI(PPC_R5, 0); // Mandatory 0-out for non-ROM execution
			return;
		}

		// Mirrors dataTicksAccess32/16's own range check exactly: recharge only
		// applies for bank in [2,7] (EWRAM/IWRAM). The previous version tested
		// `bank < 8`, which wrongly let banks 0/1 (BIOS / unused) take the
		// recharge path instead of flushing.
		*ptr++ = PPC_CMPWI(0, bankReg, 2);
		u32* branchLt2 = ptr++; // BLT -> outside RAM (low), flush
		*ptr++ = PPC_CMPWI(0, bankReg, 7);
		u32* branchGt7 = ptr++; // BGT -> outside RAM (high), flush

		*ptr++ = PPC_CMPWI(0, busPrefetchReg, 0);
		u32* branchNoRecharge = ptr++;

		// --- Recharge path (bank in [2,7]) ---------------------------------
		// Clamp the raw table wait-state to >=1, exactly mirroring GBAcpu.h's
		// branchless `value | ((value - 1) >> 31)` trick -- a table entry of 0
		// (IWRAM) still buys a real, single-cycle-wide recharge, never a
		// zero-width one. NOTE: this must be a LOGICAL shift (SRWI), not
		// arithmetic -- we want 0/1, not 0/-1.
		*ptr++ = PPC_ADDI(scratchReg, dataWaitStateReg, -1);
		*ptr++ = PPC_SRWI(scratchReg, scratchReg, 31);
		*ptr++ = PPC_OR(scratchReg, dataWaitStateReg, scratchReg);

		// Every register in this batch (the single leading register, or the
		// whole trailing sequential run) shares the SAME per-register
		// wait-state, so applying the interpreter's own recurrence
		//   busPrefetchCount = ((busPrefetchCount + 1) << waitState) - 1
		// `transferCount` times in a row telescopes into ONE combined shift:
		//   ((R5 + 1) << (waitState * transferCount)) - 1
		if (transferCount > 1) {
			*ptr++ = PPC_MULLI(scratchReg, scratchReg, transferCount);
		}

		// Clamp the combined shift to 31: PowerPC's `slw` treats a shift count
		// >=32 as "result 0", which would corrupt the trailing "-1" into
		// 0xFFFFFFFF instead of saturating the way real per-register u32 math
		// gradually would. PUSH/POP/LDM/STM only ever see IWRAM/EWRAM's small
		// fixed latencies in practice, so this is a safety net, not a path hit
		// in normal play.
		*ptr++ = PPC_CMPWI(0, scratchReg, 31);
		u32* branchNoClamp = ptr++;
		*ptr++ = PPC_LI(scratchReg, 31);
		*branchNoClamp = PPC_BLE((u32)((ptr - branchNoClamp) * 4));

		*ptr++ = PPC_ADDI(PPC_R5, PPC_R5, 1);
		*ptr++ = PPC_SLW(PPC_R5, PPC_R5, scratchReg);
		*ptr++ = PPC_ADDI(PPC_R5, PPC_R5, -1);
		u32* branchToDone = ptr++;

		// Outside [2,7]: full flush, matching busPrefetchCount = 0.
		*branchLt2 = PPC_BLT((u32)((ptr - branchLt2) * 4));
		*branchGt7 = PPC_BGT((u32)((ptr - branchGt7) * 4));
		*ptr++ = PPC_LI(PPC_R5, 0);

		*branchNoRecharge = PPC_BEQ((u32)((ptr - branchNoRecharge) * 4));
		*branchToDone = PPC_B((u32)((ptr - branchToDone) * 4));
	};
	
	// Dynamic N-Cycle Penalty Check
	// Mirrors codeTicksAccess16 (GBAcpu.h) exactly, instead of assuming every hit is
	// worth the full S8 baseline the caller already baked into chunkStaticCycles:
	//   bit0 set, bit1 clear -> consume 1 bit,  real cost (S8-1): credit 1 off the baseline
	//   bit0 set, bit1 set   -> consume 2 bits, real cost 0:      credit the whole S8 baseline
	//   bit0 clear (miss)    -> R5 = 0, real cost N8: add (N8-S8) on top of the baseline
	// R5's low byte is treated as a bit-queue (consumed via right-shift), matching
	// EmitPrefetchSync's representation -- not a plain counter, which drifts out of
	// sync with it (3-1=2, but 3>>1=1 -- not the same state).
	auto EmitDynamicNCyclePenalty = [&](u32*& ptr, u32 pc) {
		u32 bank = (pc >> 24) & 15;
		if (bank < 0x08 || bank > 0x0D) {
			// Zero out prefetch buffer state for non-ROM trace executions
			*ptr++ = PPC_LI(PPC_R5, 0);
			return;
		}

		u32 S8 = memoryWaitSeq[bank];
		if (S8 == 0) S8 = 1;
		u32 N8 = memoryWait[bank];

		*ptr++ = PPC_RLWINM(PPC_R8, PPC_R5, 0, 31, 31); // R8 = R5 & 1 (bit0: hit flag)
		*ptr++ = PPC_CMPWI(0, PPC_R8, 0);
		u32* branchMiss = ptr++; // BEQ -> miss

		*ptr++ = PPC_RLWINM(PPC_R8, PPC_R5, 0, 30, 30); // R8 = R5 & 2 (bit1: shift selector)
		*ptr++ = PPC_CMPWI(0, PPC_R8, 0);
		u32* branchShift2 = ptr++; // BNE -> shift == 2

		// shift == 1: consume 1 bit, credit (S8-1) off the baked-in S8 baseline
		*ptr++ = PPC_RLWINM(PPC_R10, PPC_R5, 0, 0, 23);  // R10 = upper bits (preserve)
		*ptr++ = PPC_RLWINM(PPC_R8, PPC_R5, 0, 24, 31);  // R8 = R5 & 0xFF
		*ptr++ = PPC_SRWI(PPC_R8, PPC_R8, 1);
		*ptr++ = PPC_OR(PPC_R5, PPC_R10, PPC_R8);
		if (S8 >= 1) *ptr++ = PPC_ADDI(PPC_R3, PPC_R3, -1);
		u32* branchDone1 = ptr++;

		// shift == 2: consume 2 bits, credit the full S8 baseline (real cost is 0)
		*branchShift2 = PPC_BNE((u32)((ptr - branchShift2) * 4));
		*ptr++ = PPC_RLWINM(PPC_R10, PPC_R5, 0, 0, 23);
		*ptr++ = PPC_RLWINM(PPC_R8, PPC_R5, 0, 24, 31);
		*ptr++ = PPC_SRWI(PPC_R8, PPC_R8, 2);
		*ptr++ = PPC_OR(PPC_R5, PPC_R10, PPC_R8);
		if (S8 > 0) *ptr++ = PPC_ADDI(PPC_R3, PPC_R3, -(s32)S8);
		u32* branchDone2 = ptr++;

		// miss: full reset, upgrade the baked-in S8 baseline to N8
		*branchMiss = PPC_BEQ((u32)((ptr - branchMiss) * 4));
		*ptr++ = PPC_LI(PPC_R5, 0);
		if (N8 > S8) *ptr++ = PPC_ADDI(PPC_R3, PPC_R3, (s32)(N8 - S8));

		*branchDone1 = PPC_B((u32)((ptr - branchDone1) * 4));
		*branchDone2 = PPC_B((u32)((ptr - branchDone2) * 4));
	};

	// Mirrors dataTicksAccess16/32/Seq16/Seq32's side effect on busPrefetchCount for a
	// SINGLE data access (Format 7-11 single load/store -- the ones that never call
	// RECHARGE_PREFETCH directly, but still touch the buffer through this side channel):
	//   bank outside RAM [2,7]        -> busPrefetchCount = 0
	//   bank in [2,7] AND R5 == 0     -> busPrefetchCount = (1 << waitState) - 1
	//   bank in [2,7] AND R5 != 0     -> unchanged (interpreter's "busPrefetch" bool was
	//                                    false, since it only latches true when
	//                                    busPrefetchCount==0 at THIS instruction's entry)
	// R5==0 stands in for that per-instruction "busPrefetch" bool directly, because
	// nothing earlier in this instruction's own emission touches R5.
	auto EmitSingleAccessRecharge = [&](u32*& ptr, u32 bankReg, u32 dataWaitReg, u32 scratchReg) {
		// GATE: dataTicksAccess32/16 only ever prime busPrefetchCount when the global
		// busPrefetchEnable is true (UPDATE_BUS_PREFETCH, GBA-thumb.cpp). This is
		// WAITCNT-derived runtime state, not a constant -- confirmed off for this ROM
		// right now. Missing this check primed R5 unconditionally whenever R5==0.
		u32 enableAddr = (u32)&busPrefetchEnable;
		*ptr++ = PPC_LIS(scratchReg, enableAddr >> 16);
		*ptr++ = PPC_ORI(scratchReg, scratchReg, enableAddr & 0xFFFF);
		*ptr++ = PPC_LBZ(scratchReg, scratchReg, 0);
		*ptr++ = PPC_CMPWI(0, scratchReg, 0);
		u32* branchDisabled = ptr++; // BEQ -> prefetch disabled, R5 stays untouched

		*ptr++ = PPC_CMPWI(0, bankReg, 2);
		u32* branchLt2 = ptr++;                 // BLT -> outside RAM (low)

		*ptr++ = PPC_CMPWI(0, bankReg, 7);
		u32* branchGt7 = ptr++;                 // BGT -> outside RAM (high)

		*ptr++ = PPC_CMPWI(0, PPC_R5, 0);
		u32* branchAlreadyPrimed = ptr++;       // BNE -> R5 already nonzero, leave untouched

		*ptr++ = PPC_CMPWI(0, dataWaitReg, 0);
		u32* branchWaitNonzero = ptr++;         // BNE -> use dataWaitReg as-is
		*ptr++ = PPC_LI(scratchReg, 1);
		u32* branchToShift = ptr++;

		*branchWaitNonzero = PPC_BNE((u32)((ptr - branchWaitNonzero) * 4));
		*ptr++ = PPC_OR(scratchReg, dataWaitReg, dataWaitReg);

		*branchToShift = PPC_B((u32)((ptr - branchToShift) * 4));
		// R5 = (1 << waitState) - 1
		*ptr++ = PPC_LI(PPC_R5, 1);
		*ptr++ = PPC_SLW(PPC_R5, PPC_R5, scratchReg);
		*ptr++ = PPC_ADDI(PPC_R5, PPC_R5, -1);
		u32* branchToDone = ptr++;

		*branchLt2 = PPC_BLT((u32)((ptr - branchLt2) * 4));
		*branchGt7 = PPC_BGT((u32)((ptr - branchGt7) * 4));
		*ptr++ = PPC_LI(PPC_R5, 0);             // outside RAM range: flush

		*branchAlreadyPrimed = PPC_BNE((u32)((ptr - branchAlreadyPrimed) * 4));
		*branchToDone = PPC_B((u32)((ptr - branchToDone) * 4));

		*branchDisabled = PPC_BEQ((u32)((ptr - branchDisabled) * 4)); // <-- lands here, R5 untouched
	};

	while (!endBlock && instrCount < JIT_TRACE_MAX_INSTRUCTIONS) {
		u32 lockedMask = 0; // Reset locked tracking pins per guest execution step

		// BUFFER OVERFLOW PROTECTION: Ensure we have enough words for the worst-case instruction + Epilogue
		if (arenaAllocated && (emitPtr - blockStart) > (s32)(MAX_WORDS - EPILOGUE_RESERVE_WORDS - bailoutCount * MAX_BAILOUT_STUB_WORDS - smcBailoutCount * MAX_SMC_BAILOUT_STUB_WORDS)) {
			endBlock = true;
			JIT_LOG_BAILOUT(currentPC, 0, BAILOUT_BUFFER_OVERFLOW);
			break;
		}

		u16 opcode = CPUReadHalfWord(currentPC);

		// =====================================================================
		// O(1) HARDWARE JUMP TABLE: INSTRUCTION DECODING
		// Right-shifting by 11 groups the 16-bit opcode space into exactly 32 buckets.
		// =====================================================================
		switch (opcode >> 11) {
			// -----------------------------------------------------------------
			// THUMB Format 1: LSL / LSR / ASR
			// Covers: 0x0000 - 0x17FF
			// -----------------------------------------------------------------
			case 0: case 1: case 2: {
				EnsureArenaAllocated();

				u8 rd = opcode & 0x07;
				u8 rs = (opcode >> 3) & 0x07;
				u8 offset = (opcode >> 6) & 0x1F;
				u8 op = (opcode >> 11) & 0x03; // 0=LSL, 1=LSR, 2=ASR

				u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
				u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask); // True: Rd is completely overwritten

				if (op == 0) { // LSL
					if (offset == 0) {
						*emitPtr++ = PPC_OR(hostRd, hostRs, hostRs); // MOV
					} else {
						// Correct IBM Bit-Math: Rotate Left by (offset)
						EmitFlagBit(FLAG_C, hostRs, offset);
						*emitPtr++ = PPC_RLWINM(hostRd, hostRs, offset, 0, 31 - offset);
					}
				}
				else if (op == 1) { // LSR
					if (offset == 0) {
						// LSR #32: ARM bit 31 (IBM bit 0) goes to carry. Rotate Left by 1.
						EmitFlagBit(FLAG_C, hostRs, 1);
						*emitPtr++ = PPC_LI(hostRd, 0);
					} else {
						// Correct IBM Bit-Math: Rotate Left by (33 - offset) & 31
						EmitFlagBit(FLAG_C, hostRs, (33 - offset) & 31);
						*emitPtr++ = PPC_SRWI(hostRd, hostRs, offset);
					}
				}
				else if (op == 2) { // ASR
					if (offset == 0) {
						// ASR #32: ARM bit 31 (IBM bit 0) goes to carry. Rotate Left by 1.
						EmitFlagBit(FLAG_C, hostRs, 1);

						// Protect host XER CA flag from being clobbered by srawi
						*emitPtr++ = PPC_MFXER(PPC_R10);
						*emitPtr++ = PPC_SRAWI(hostRd, hostRs, 31);
						*emitPtr++ = PPC_MTXER(PPC_R10);
					} else {
						EmitFlagBit(FLAG_C, hostRs, (33 - offset) & 31);

						// Protect host XER CA flag from being clobbered by srawi
						*emitPtr++ = PPC_MFXER(PPC_R10);
						*emitPtr++ = PPC_SRAWI(hostRd, hostRs, offset);
						*emitPtr++ = PPC_MTXER(PPC_R10);
					}
				}

				// Extract N and Z Flags natively from the host register
				EmitNZFlags(hostRd);

				AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
				break;
			}

			// -----------------------------------------------------------------
			// THUMB Format 2: ADD / SUB (Register & Immediate)
			// Covers: 0x1800 - 0x1FFF
			// -----------------------------------------------------------------
			case 3: {
				EnsureArenaAllocated();

				u8 rd = opcode & 0x07;
				u8 rs = (opcode >> 3) & 0x07;
				u8 type = (opcode >> 9) & 0x03; // 0=ADD reg, 1=SUB reg, 2=ADD imm, 3=SUB imm
				u8 rn_imm = (opcode >> 6) & 0x07;

				u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
				u32 hostRn = 0;
				if (type == 0 || type == 1) hostRn = ReadGBAReg(rn_imm, emitPtr, lockedMask); // read BEFORE write
				u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask);

				// Stage the right-hand operand natively into R12
				if (type == 0 || type == 1) {
					*emitPtr++ = PPC_OR(PPC_R12, hostRn, hostRn);
				} else {
					*emitPtr++ = PPC_LI(PPC_R12, rn_imm);
				}

				// Execute Math utilizing Broadway's Fixed-Point Exception Register (XER)
				if (type == 0 || type == 2) *emitPtr++ = PPC_ADDCO(hostRd, hostRs, PPC_R12); // ADD
				else                        *emitPtr++ = PPC_SUBFCO(hostRd, PPC_R12, hostRs); // SUB (Rs - R12)

				// Extract Hardware C and V Flags from XER (Branchless)
				EmitCVFlagsFromXER(PPC_R11);

				// Extract N and Z Flags
				EmitNZFlags(hostRd);

				AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Format 3: Move, Compare, Add, Subtract Immediate
			// Covers: 0x2000 - 0x3FFF
			// -----------------------------------------------------------------
			case 4: case 5: case 6: case 7: {
				u8 op = (opcode >> 11) & 0x03; // mathematically isolates to 0=MOV, 1=CMP, 2=ADD, 3=SUB
				u8 rd = (opcode >> 8) & 0x07;
				u8 imm = opcode & 0xFF;

				EnsureArenaAllocated();

				if (op == 0) { // MOV
					// Optimization: Full overwrite skips the underlying LWZ fetch
					u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask);
					*emitPtr++ = PPC_LI(hostRd, imm);

					// N and Z are both fully known at JIT-compile time for an 8-bit
					// unsigned immediate: N is always 0, Z is `imm == 0`.
					EmitFlagConstant(FLAG_N, false);
					EmitFlagConstant(FLAG_Z, imm == 0);
				} else {
					u32 hostRd = ReadGBAReg(rd, emitPtr, lockedMask);
					*emitPtr++ = PPC_LI(PPC_R12, imm);

					if (op == 1) { // CMP (Rd - Imm, result discarded)
						*emitPtr++ = PPC_SUBFCO(PPC_R11, PPC_R12, hostRd);
					} else if (op == 2) { // ADD
						hostRd = WriteGBAReg(rd, emitPtr, false, lockedMask); // Mark Dirty
						*emitPtr++ = PPC_ADDCO(hostRd, hostRd, PPC_R12);
					} else if (op == 3) { // SUB
						hostRd = WriteGBAReg(rd, emitPtr, false, lockedMask); // Mark Dirty
						*emitPtr++ = PPC_SUBFCO(hostRd, PPC_R12, hostRd);
					}

					EmitCVFlagsFromXER(PPC_R10);

					// Extract N and Z Flags branchlessly
					u32 flagSrc = hostRd;
					if (op == 1) flagSrc = PPC_R11;
					EmitNZFlags(flagSrc);
				}
				AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Formats 4 & 5: ALU Ops, High-Reg Math, and BX
			// Covers: 0x4000 - 0x47FF
			// -----------------------------------------------------------------
			case 8: {
				if ((opcode & 0x0400) == 0) {
					// THUMB Format 4 - ALU Operations (0x4000 - 0x43FF)
					u8 op = (opcode >> 6) & 0x0F;
					u8 rs = (opcode >> 3) & 0x07;
					u8 rd = opcode & 0x07;

					if (op == 10) { // CMP (Compare)
						EnsureArenaAllocated();
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						u32 hostRd = ReadGBAReg(rd, emitPtr, lockedMask); // CMP does not modify Rd

						*emitPtr++ = PPC_SUBFCO(PPC_R12, hostRs, hostRd); // R12 = Rd - Rs

						EmitCVFlagsFromXER(PPC_R11);
						EmitNZFlags(PPC_R12);

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 0 || op == 1 || op == 12 || op == 14) { // AND, EOR, ORR, BIC
						EnsureArenaAllocated();
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						u32 hostRd = WriteGBAReg(rd, emitPtr, false, lockedMask); // Reads Rd, then modifies it

						if (op == 0)  *emitPtr++ = PPC_AND(hostRd, hostRd, hostRs);
						if (op == 1)  *emitPtr++ = PPC_XOR(hostRd, hostRd, hostRs);
						if (op == 12) *emitPtr++ = PPC_OR(hostRd, hostRd, hostRs);
						if (op == 14) *emitPtr++ = PPC_ANDC(hostRd, hostRd, hostRs); // BIC

						// Extract N and Z Flags
						EmitNZFlags(hostRd);

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 5 || op == 6) { // ADC / SBC
						EnsureArenaAllocated();
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						u32 hostRd = WriteGBAReg(rd, emitPtr, false, lockedMask); // Reads Rd, then modifies it

						// Read the GBA Carry Flag dynamically
						u8 fC_in = ReadFlag(FLAG_C, emitPtr, PPC_R12);

						// Magic 1-cycle trick to push the GPR Carry flag natively into the XER CA bit
						// If fC_in == 0: 0 + (-1) generates NO carry (CA = 0)
						// If fC_in == 1: 1 + (-1) generates a carry out (CA = 1)
						*emitPtr++ = PPC_ADDIC(PPC_R12, fC_in, -1);

						if (op == 5) { // ADC (Rd = Rd + Rs + C)
							*emitPtr++ = PPC_ADDEO(hostRd, hostRd, hostRs);
						} else { // SBC (Rd = Rd - Rs - !C) -> (Rd + ~Rs + C)
							// PPC_SUBFEO computes: rD = rB + ~rA + CA
							// To match ARM, rB must be Rd, and rA must be Rs.
							*emitPtr++ = PPC_SUBFEO(hostRd, hostRs, hostRd);
						}

						// Extract Hardware C and V Flags from XER natively
						EmitCVFlagsFromXER(PPC_R11);

						// Extract N and Z Flags natively from the host register
						EmitNZFlags(hostRd);

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 9) { // NEG (Rd = 0 - Rs)
						EnsureArenaAllocated();
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask); // Fully overwrites Rd

						*emitPtr++ = PPC_LI(PPC_R12, 0); // Load 0 into scratch
						*emitPtr++ = PPC_SUBFCO(hostRd, hostRs, PPC_R12); // Rd = R12 (0) - Rs

						// Extract Hardware C and V Flags natively from XER
						EmitCVFlagsFromXER(PPC_R11);

						// Extract N and Z Flags
						EmitNZFlags(hostRd);

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 15) { // MVN (Bitwise NOT: Rd = ~Rs)
						EnsureArenaAllocated();
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask); // Fully overwrites Rd

						*emitPtr++ = PPC_NOR(hostRd, hostRs, hostRs);

						EmitNZFlags(hostRd); // MVN only updates N and Z

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 8) { // TST (AND flags only, discard result)
						EnsureArenaAllocated();
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						u32 hostRd = ReadGBAReg(rd, emitPtr, lockedMask); // TST does not modify Rd

						*emitPtr++ = PPC_AND(PPC_R12, hostRd, hostRs); // R12 = Rd & Rs

						EmitNZFlags(PPC_R12);

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 13) { // MUL (Rd = Rd * Rs)
					    EnsureArenaAllocated();

					    // MUL's internal multiply cycles recharge the ROM prefetch buffer
					    // mid-instruction (see below), so it has to be its own chunk boundary:
					    // the PRIOR chunk must be resolved using R5's state from BEFORE that
					    // recharge. Previously this was deferred into the shared
					    // chunkStaticCycles/EmitPrefetchSync bulk refund, which let instructions
					    // that executed chronologically BEFORE the MUL retroactively "borrow"
					    // hit credit the MUL only just generated (confirmed via hand-traced
					    // mismatch: 3 hits were refunded across 5 instructions when only the
					    // MUL's own trailing fetch ever legitimately saw a primed buffer).
					    EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles, chunkStartPC);
					    ResetChunkTracking(currentPC);

					    u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
					    u32 hostRd = WriteGBAReg(rd, emitPtr, false, lockedMask); // Reads Rd, then modifies it

					    // thumb43_1's real cost depends on the ORIGINAL Rd's magnitude
					    // (ARM7TDMI multiply early-termination): rm = |original Rd|-ish
					    // (sign-complemented if negative), active_bits = 31-clz(rm|1),
					    // cost = 2 + (active_bits>>3) [0..3] + codeTicksAccessSeq16(armNextPC).
					    // Save the original Rd before MULLW overwrites it.
					    *emitPtr++ = PPC_OR(PPC_R11, hostRd, hostRd);
					    *emitPtr++ = PPC_MULLW(hostRd, hostRd, hostRs);

					    // rm = (original Rd < 0) ? ~original Rd : original Rd - branchless
					    // via arithmetic-shift sign mask (0 or -1), same trick as thumb43_1.
					    *emitPtr++ = PPC_MFXER(PPC_R10); // Protect host XER CA flag from srawi
					    *emitPtr++ = PPC_SRAWI(PPC_R12, PPC_R11, 31);
					    *emitPtr++ = PPC_MTXER(PPC_R10);
					    *emitPtr++ = PPC_XOR(PPC_R11, PPC_R11, PPC_R12);
					    *emitPtr++ = PPC_ORI(PPC_R11, PPC_R11, 1); // avoid clz(0)

					    // active_bits = 31 - cntlzw(rm); (>>3) maps 0-31 to 0..3
					    *emitPtr++ = PPC_CNTLZW(PPC_R12, PPC_R11);
					    *emitPtr++ = PPC_LI(PPC_R10, 31);
					    *emitPtr++ = PPC_SUBF(PPC_R12, PPC_R12, PPC_R10);
					    *emitPtr++ = PPC_SRWI(PPC_R12, PPC_R12, 3);
					    *emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R12); // R3 += m
					    *emitPtr++ = PPC_ADDI(PPC_R3, PPC_R3, 2);       // R3 += fixed 2-cycle overhead

					    // thumb43_1: MUL's internal multiply cycles run with the bus free, so the
					    // interpreter treats that window exactly like a recharge (gated on
					    // busPrefetchEnable, same as every other recharge path):
					    //   busPrefetchCount = (busPrefetchCount << clockTicks) | (0xFF >> (8 - clockTicks))
					    // where clockTicks == 1 + m here.
					    u32 enableAddr = (u32)&busPrefetchEnable;
					    *emitPtr++ = PPC_LIS(PPC_R11, enableAddr >> 16);
					    *emitPtr++ = PPC_ORI(PPC_R11, PPC_R11, enableAddr & 0xFFFF);
					    *emitPtr++ = PPC_LBZ(PPC_R11, PPC_R11, 0);
					    *emitPtr++ = PPC_CMPWI(0, PPC_R11, 0);
					    u32* branchNoRecharge = emitPtr++; // BEQ -> prefetch disabled, R5 untouched

					    *emitPtr++ = PPC_ADDI(PPC_R10, PPC_R12, 1);       // R10 = clockTicks = 1 + m
					    *emitPtr++ = PPC_SLW(PPC_R5, PPC_R5, PPC_R10);    // R5 <<= clockTicks
					    *emitPtr++ = PPC_LI(PPC_R11, 8);
					    *emitPtr++ = PPC_SUBF(PPC_R11, PPC_R10, PPC_R11); // R11 = 8 - clockTicks
					    *emitPtr++ = PPC_LI(PPC_R12, 0xFF);
					    *emitPtr++ = PPC_SRW(PPC_R12, PPC_R12, PPC_R11);  // R12 = 0xFF >> (8 - clockTicks)
					    *emitPtr++ = PPC_OR(PPC_R5, PPC_R5, PPC_R12);     // R5 |= mask

					    *branchNoRecharge = PPC_BEQ((u32)((emitPtr - branchNoRecharge) * 4));

					    // MUL's own trailing codeTicksAccessSeq16(armNextPC) call must resolve
					    // immediately against the R5 state just written above, as its own
					    // self-contained 1-instruction "chunk" -- for the same reason as the
					    // recharge itself, this can't be left for the next chunk boundary to
					    // pick up, or later instructions will wrongly inherit its hit credit.
					    EmitPrefetchSync(emitPtr, 1, STATIC_CODE_TICKS_SEQ16(currentPC + 2), currentPC + 2);
					    ResetChunkTracking(currentPC);

					    // MUL only updates N and Z in Thumb
					    EmitNZFlags(hostRd);
					}
					else if (op == 11) { // CMN (Compare Negative: Rd + Rs)
						EnsureArenaAllocated();
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						u32 hostRd = ReadGBAReg(rd, emitPtr, lockedMask); // CMN does not modify Rd

						*emitPtr++ = PPC_ADDCO(PPC_R12, hostRd, hostRs); // R12 = Rd + Rs

						// Extract Hardware C and V Flags from XER (Branchless)
						EmitCVFlagsFromXER(PPC_R11);

						// Extract N and Z Flags natively
						EmitNZFlags(PPC_R12);

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 2 || op == 3 || op == 4 || op == 7) {
						// Dynamic Shifts: LSL, LSR, ASR, ROR (by register)
						EnsureArenaAllocated();
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						u32 hostRd = WriteGBAReg(rd, emitPtr, false, lockedMask); // Reads, then modifies Rd

						// ARM restricts shift amount to bottom 8 bits for register shifts
						*emitPtr++ = PPC_RLWINM(PPC_R12, hostRs, 0, 24, 31); // R12 = Rs & 0xFF

						// Skip the shift operation entirely if the shift amount is 0 (Rd and C are unchanged)
						*emitPtr++ = PPC_CMPWI(0, PPC_R12, 0);
						u32* branchSkip = emitPtr++;

						// Dynamic carry flag extraction
						// Mathematically extract the final shifted-out bit before the native shift destroys it
						if (op == 2) {
						    // LSL: The last shifted out bit is at position (32 - shift_amount)
						    *emitPtr++ = PPC_LI(PPC_R11, 32);
						    *emitPtr++ = PPC_SUBF(PPC_R11, PPC_R12, PPC_R11); // R11 = 32 - Rs
						    *emitPtr++ = PPC_SRW(PPC_R10, hostRd, PPC_R11);   // R10 = hostRd >> (32 - Rs)
						} else if (op == 3 || op == 4 || op == 7) {
						    // LSR, ASR, ROR: The last shifted out bit is at position (shift_amount - 1)
						    *emitPtr++ = PPC_ADDI(PPC_R11, PPC_R12, -1);      // R11 = Rs - 1
						    *emitPtr++ = PPC_SRW(PPC_R10, hostRd, PPC_R11);   // R10 = hostRd >> (Rs - 1)
						}

						// Funnel the extracted LSB into the packed flag register
						EmitFlagBit(FLAG_C, PPC_R10, 0);

						if (op == 2) { // LSL
							*emitPtr++ = PPC_SLW(hostRd, hostRd, PPC_R12);
						} else if (op == 3) { // LSR
							*emitPtr++ = PPC_SRW(hostRd, hostRd, PPC_R12);
						} else if (op == 4) { // ASR
							*emitPtr++ = PPC_SRAW(hostRd, hostRd, PPC_R12);
						} else if (op == 7) { // ROR
							*emitPtr++ = PPC_LI(PPC_R11, 32);
							*emitPtr++ = PPC_SUBF(PPC_R11, PPC_R12, PPC_R11);       // R11 = 32 - Shift
							*emitPtr++ = PPC_RLWNM(hostRd, hostRd, PPC_R11, 0, 31); // Rotate Left by (32 - Rs)
						}

						// Extract N and Z Flags natively
						EmitNZFlags(hostRd);

						// Back-patch the skip branch
						*branchSkip = PPC_BEQ((u32)((emitPtr - branchSkip) * 4));

						// Matches thumb40_2 / thumb40_3 / thumb41_0 / thumb41_3:
						// clockTicks = codeTicksAccessSeq16(armNextPC) + 1;
						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
				}
				else if (((opcode >> 8) & 0x03) != 3) {
					// THUMB Format 5 - High Register Operations (ADD / CMP / MOV)
					u8 op = (opcode >> 8) & 0x03; // 0=ADD, 1=CMP, 2=MOV
					u8 h1 = (opcode >> 7) & 0x01;
					u8 h2 = (opcode >> 6) & 0x01;
					u8 rs = (opcode >> 3) & 0x07;
					u8 rd = opcode & 0x07;

					u8 actualRs = rs | (h2 << 3);
					u8 actualRd = rd | (h1 << 3);

					// Modifying the Program Counter directly triggers a branch pipeline flush.
					// We bail these out to C++ to handle the complex timing sync.
					// NOTE: CMP (op == 1) only reads Rd, it does not modify it, so skip bailout!
					if (actualRd == 15 && op != 1) {
						endBlock = true;
						JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_CONDITIONAL_BRANCH);
						break;
					}

					EnsureArenaAllocated();

					if (op == 1) { // CMP
						u32 regRd = PPC_R11;
						if (actualRd != 15) regRd = ReadGBAReg(actualRd, emitPtr, lockedMask);
						
						u32 regRs = PPC_R10;
						if (actualRs != 15) regRs = ReadGBAReg(actualRs, emitPtr, lockedMask);

						// Stage PC natively into scratch registers if it is used as an operand
						if (actualRd == 15) {
							*emitPtr++ = PPC_LIS(regRd, (currentPC + 4) >> 16);
							*emitPtr++ = PPC_ORI(regRd, regRd, (currentPC + 4) & 0xFFFF);
						}
						if (actualRs == 15) {
							*emitPtr++ = PPC_LIS(regRs, (currentPC + 4) >> 16);
							*emitPtr++ = PPC_ORI(regRs, regRs, (currentPC + 4) & 0xFFFF);
						}

						// Execute Math utilizing Broadway's Fixed-Point Exception Register (XER)
						*emitPtr++ = PPC_SUBFCO(PPC_R12, regRs, regRd);

						// Extract Hardware C and V Flags from XER (Branchless)
						EmitCVFlagsFromXER(PPC_R10);

						// Extract N and Z Flags from the Result (PPC_R12)
						EmitNZFlags(PPC_R12);

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 2) { // MOV
						u32 regRs = 0;
						if (actualRs != 15) regRs = ReadGBAReg(actualRs, emitPtr, lockedMask); // read before write
						u32 regRd = WriteGBAReg(actualRd, emitPtr, true, lockedMask); // Rd != 15 due to bailout

						if (actualRs == 15) {
							*emitPtr++ = PPC_LIS(regRd, (currentPC + 4) >> 16);
							*emitPtr++ = PPC_ORI(regRd, regRd, (currentPC + 4) & 0xFFFF);
						} else {
							*emitPtr++ = PPC_OR(regRd, regRs, regRs);
						}

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
					else if (op == 0) { // ADD
						u32 regRs = 0;
						if (actualRs != 15) regRs = ReadGBAReg(actualRs, emitPtr, lockedMask); // read before write
						u32 regRd = WriteGBAReg(actualRd, emitPtr, false, lockedMask); // Rd != 15 due to bailout

						if (actualRs == 15) {
							*emitPtr++ = PPC_LIS(PPC_R12, (currentPC + 4) >> 16);
							*emitPtr++ = PPC_ORI(PPC_R12, PPC_R12, (currentPC + 4) & 0xFFFF);
							*emitPtr++ = PPC_ADD(regRd, regRd, PPC_R12);
						} else {
							*emitPtr++ = PPC_ADD(regRd, regRd, regRs);
						}

						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
					}
				}
				else if ((opcode & 0xFF00) == 0x4700) {
					// THUMB Format 5 - Branch Exchange (BX Rs)
					EnsureArenaAllocated();
					u8 rs = (opcode >> 3) & 0x0F;

					// FLUSH DIRTY FLAGS AND REGISTERS: Crucial sync before a dynamic block exit
					EmitEagerStateFlush();

					// Synchronize outResult metadata before dynamic exit
					EmitResultMetadata(emitPtr, instrCount + 1, 0);

					// Protect against dynamic reads of R15 causing a stale PC desync
					if (rs == 15) {
						*emitPtr++ = PPC_LIS(PPC_R12, (currentPC + 4) >> 16);
						*emitPtr++ = PPC_ORI(PPC_R12, PPC_R12, (currentPC + 4) & 0xFFFF);
					} else {
						u32 hostRs = ReadGBAReg(rs, emitPtr, lockedMask);
						*emitPtr++ = PPC_OR(PPC_R12, hostRs, hostRs);
					}

					// Extract Bit 0 to check if we are switching to ARM mode
					*emitPtr++ = PPC_RLWINM(PPC_R11, PPC_R12, 0, 31, 31);
					*emitPtr++ = PPC_CMPWI(0, PPC_R11, 0);

					u32* branchArmSwitch = emitPtr++;
					RegisterBailout(branchArmSwitch, COND_BEQ, currentPC, chunkStaticCycles);

					// TRUE PATH: Stay in THUMB, exit block dynamically

					// PIPELINE SYNC: Emit static prefetch sync for the chunk BEFORE the branch
					EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles, chunkStartPC);
					*emitPtr++ = PPC_LI(PPC_R5, 0); // BX flushes prefetch buffer BEFORE cost calculation!
					
					*emitPtr++ = PPC_ADDI(PPC_R3, PPC_R3, 3); // Internal cycles

					// 1. Target PC to R4 (Must happen BEFORE dynamic math)
					*emitPtr++ = PPC_RLWINM(PPC_R4, PPC_R12, 0, 0, 30); // R4 = TargetPC & ~1

					// 2. Extract Target Bank into R8: R8 = (R4 >> 24) & 15
					*emitPtr++ = PPC_RLWINM(PPC_R8, PPC_R4, 24, 28, 31);

					// 3. Fetch N-Cycle (Non-Sequential) Waitstate for Target
					*emitPtr++ = PPC_LIS(PPC_R9, ((u32)memoryWait) >> 16);
					*emitPtr++ = PPC_ORI(PPC_R9, PPC_R9, ((u32)memoryWait) & 0xFFFF);
					*emitPtr++ = PPC_LBZX(PPC_R10, PPC_R9, PPC_R8); // R10 = W_Ntarget

					// 4. Fetch S-Cycle (Sequential) Waitstate for Target
					*emitPtr++ = PPC_LIS(PPC_R9, ((u32)memoryWaitSeq) >> 16);
					*emitPtr++ = PPC_ORI(PPC_R9, PPC_R9, ((u32)memoryWaitSeq) & 0xFFFF);
					*emitPtr++ = PPC_LBZX(PPC_R11, PPC_R9, PPC_R8); // R11 = W_Starget

					// 5. Add dynamic waitstates to cycle accumulator (1N + 2S)
					*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R10);  // + 1N
					*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R11);  // + 1S
					*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R11);  // + 1S (Pipeline filled)

					*emitPtr++ = PPC_OR(PPC_R29, PPC_R4, PPC_R4); // Sync GBA PC (R29) with target

					// Do NOT call linkerStubAddress. Return to C++ host instead.
					s32 returnOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
					*emitPtr++ = PPC_B(returnOffset);

					endBlock = true;
					blockTerminatedEarly = true;
				}
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Format 6: PC-Relative Load (LDR Rd, [PC, #Imm])
			// Covers: 0x4800 - 0x4FFF
			// -----------------------------------------------------------------
			case 9: {
				u8 rd = (opcode >> 8) & 0x07;
				u8 imm = opcode & 0xFF;
				u32 targetAddr = ((currentPC + 4) & ~3) + (imm << 2);

				u8 bank = targetAddr >> 24;
				// ONLY statically bake BIOS (0x00) and ROM (0x08-0x0D).
				// Bank 0x0E+ contains SRAM/Registers which mutate!
				if (bank == 0x00 || (bank >= 0x08 && bank <= 0x0D)) {
					EnsureArenaAllocated();

					// Sync the pipeline BEFORE processing the load to balance the chunk ledger
					EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles, chunkStartPC);
					*emitPtr++ = PPC_LI(PPC_R5, 0);
					ResetChunkTracking(currentPC);

					u32 loadedValue = CPUReadMemory(targetAddr);

					// LAZY REGISTERS: Full overwrite bypasses the memory fetch
					u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask);

					if ((loadedValue & ~0x7FFF) == 0) {
						*emitPtr++ = PPC_LI(hostRd, loadedValue);
					} else if ((loadedValue & ~0xFFFF) == 0) {
						*emitPtr++ = PPC_LI(hostRd, 0);
						*emitPtr++ = PPC_ORI(hostRd, hostRd, loadedValue);
					} else if ((loadedValue & 0xFFFF) == 0) {
						*emitPtr++ = PPC_LIS(hostRd, loadedValue >> 16);
					} else {
						*emitPtr++ = PPC_LIS(hostRd, loadedValue >> 16);
						*emitPtr++ = PPC_ORI(hostRd, hostRd, loadedValue & 0xFFFF);
					}

					// Format 6 is always a 32-bit load, and its target is a compile-time
					// constant, so (unlike Format 9/10/11) the real data-access wait-state
					// cost folds directly into staticCycles here. Matches thumb48's
					// `3 + dataTicksAccess32(address) + codeTicksAccess16(armNextPC)`:
					// non-sequential code table (a memory access breaks the sequential
					// prefetch stream), +3 (load constant, not +2 which was the store one).
					AddCost(STATIC_DATA_TICKS_32(targetAddr) + STATIC_CODE_TICKS_16(currentPC) + 3);
				} else {
					endBlock = true;
					JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_UNSUPPORTED_MEM_BANK);
					break;
				}
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Formats 9, 10, 11: Unified Memory Loads AND Stores
			// Covers: 0x5000 - 0x8FFF
			// -----------------------------------------------------------------
			case 10: case 11: case 12: case 13: case 14: case 15: case 16: case 17: {
				bool isMemLoad = false;
				bool isMemStore = false;
				bool isSignExtended = false;
				u8 rd = 0, rb = 0, ro = 0, imm = 0;
				u32 accessType = 0; // 4=Word, 2=Halfword, 1=Byte

				u32 immediateOffset = 0;
				bool useRegisterOffset = false;

				// Format 9: LDR/STR Rd, [Rb, #Imm] (Word Access)
				if ((opcode & 0xF000) == 0x6000) {
					rd = opcode & 0x07;
					rb = (opcode >> 3) & 0x07;
					imm = (opcode >> 6) & 0x1F;
					immediateOffset = imm << 2;
					accessType = 4;
					isMemLoad = (opcode & 0x0800) != 0;
					isMemStore = !isMemLoad;
				}
				// Format 9: LDRB/STRB Rd, [Rb, #Imm] (Byte Access)
				else if ((opcode & 0xF000) == 0x7000) {
					rd = opcode & 0x07;
					rb = (opcode >> 3) & 0x07;
					imm = (opcode >> 6) & 0x1F;
					immediateOffset = imm; // Byte access requires no shift
					accessType = 1;
					isMemLoad = (opcode & 0x0800) != 0;
					isMemStore = !isMemLoad;
				}
				// Format 8: LDRH/STRH Rd, [Rb, #Imm] (Halfword Access)
				else if ((opcode & 0xF000) == 0x8000) {
					rd = opcode & 0x07;
					rb = (opcode >> 3) & 0x07;
					imm = (opcode >> 6) & 0x1F;
					immediateOffset = imm << 1; // Halfword access immediate offset is multiplied by 2
					accessType = 2;
					isMemLoad = (opcode & 0x0800) != 0;
					isMemStore = !isMemLoad;
				}
				// Format 10: Register Offset Loads & Stores (LDR, LDRH, LDRB, STR, STRH, STRB, LDRSB, LDRSH)
				else if ((opcode & 0xF000) == 0x5000) {
					rd = opcode & 0x07; rb = (opcode >> 3) & 0x07; ro = (opcode >> 6) & 0x07;
					u16 subOp = opcode & 0x0E00;
					useRegisterOffset = true;

					if (subOp == 0x0800) { isMemLoad = true; accessType = 4; }
					else if (subOp == 0x0A00) { isMemLoad = true; accessType = 2; }
					else if (subOp == 0x0C00) { isMemLoad = true; accessType = 1; }
					else if (subOp == 0x0000) { isMemStore = true; accessType = 4; }
					else if (subOp == 0x0200) { isMemStore = true; accessType = 2; }
					else if (subOp == 0x0400) { isMemStore = true; accessType = 1; }
					else if (subOp == 0x0600) { isMemLoad = true; accessType = 1; isSignExtended = true; } // LDRSB
					else if (subOp == 0x0E00) { isMemLoad = true; accessType = 2; isSignExtended = true; } // LDRSH
				}

				if (isMemLoad || isMemStore) {
					EnsureArenaAllocated();
					EmitEagerStateFlush(); // Clean entire state BEFORE guarded checks!

					// Emit the deferred Effective Address calculation natively into R12
					u32 hostRb = ReadGBAReg(rb, emitPtr, lockedMask);

					if (useRegisterOffset) {
						u32 hostRo = ReadGBAReg(ro, emitPtr, lockedMask);
						*emitPtr++ = PPC_ADD(PPC_R12, hostRb, hostRo);
					} else {
						*emitPtr++ = PPC_ADDI(PPC_R12, hostRb, immediateOffset);
					}

					EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles, chunkStartPC);
					ResetChunkTracking(currentPC);

					// 1. Extract Memory Bank (R12 >> 24)
					*emitPtr++ = PPC_SRWI(PPC_R11, PPC_R12, 24);
					// Stash the bank in R7 (dedicated scratch) since R11 gets
					// overwritten by the page/mask lookup below.
					*emitPtr++ = PPC_RLWINM(PPC_R7, PPC_R11, 0, 28, 31); // R7 = R11 & 15

					if (isMemStore) {
						// STORE STRICT GUARD: Only Banks 2 & 3 (WRAM) allowed
						// Branchless check: (Bank & ~1) == 2
						*emitPtr++ = PPC_RLWINM(PPC_R8, PPC_R11, 0, 0, 30); // R8 = Bank & 0xFFFFFFFE
						*emitPtr++ = PPC_CMPWI(0, PPC_R8, 2);
						u32* branchGuard1 = emitPtr++;
						RegisterBailout(branchGuard1, COND_BNE, currentPC, chunkStaticCycles);
					} else {
						// LOAD GUARD: Block BIOS (0), MMIO/Palette/VRAM/OAM (4-7), and EEPROM/SRAM (>= 0x0D)
						// 1. BIOS GUARD (Bank 0x00) - Enforce "Open-Bus" protection
						*emitPtr++ = PPC_CMPWI(0, PPC_R11, 0);
						u32* branchGuard3 = emitPtr++;
						RegisterBailout(branchGuard3, COND_BEQ, currentPC, chunkStaticCycles);

						// 2. MMIO / VRAM / PALETTE / OAM HARDWARE GUARD (Banks 0x04 to 0x07) - Trigger hardware updates
						*emitPtr++ = PPC_RLWINM(PPC_R10, PPC_R11, 30, 31, 31); // R10 = Bank >> 2
						*emitPtr++ = PPC_CMPWI(0, PPC_R10, 1);
						u32* branchGuard1 = emitPtr++;
						RegisterBailout(branchGuard1, COND_BEQ, currentPC, chunkStaticCycles);

						// 3. EEPROM/SRAM SAVE GUARD (Banks >= 0x0D) - Enforce save intercepts
						*emitPtr++ = PPC_CMPWI(0, PPC_R11, 13);
						u32* branchGuard2 = emitPtr++;
						RegisterBailout(branchGuard2, COND_BGE, currentPC, chunkStaticCycles);

						// 4. REAL-TIME CLOCK (RTC) GUARD (Bank 0x08, Offsets 0xC4-0xC8)
						// Prevent Pokémon games from fetching raw ROM data instead of the clock response.
						*emitPtr++ = PPC_CMPWI(0, PPC_R11, 8);
						u32* branchSkipRTC = emitPtr++;

						// Extract the lower 16 bits of the Effective Address (R4 = R12 & 0xFFFF)
						*emitPtr++ = PPC_RLWINM(PPC_R10, PPC_R12, 0, 16, 31);
						*emitPtr++ = PPC_CMPWI(0, PPC_R10, 0x00C4);
						u32* branchRTC_Low = emitPtr++;

						*emitPtr++ = PPC_CMPWI(0, PPC_R10, 0x00C8);
						u32* branchGuard4 = emitPtr++;
						RegisterBailout(branchGuard4, COND_BLE, currentPC, chunkStaticCycles);

						// Patch the RTC skip branches to cleanly hop over the bailout trigger
						*branchSkipRTC = PPC_BNE((u32)((emitPtr - branchSkipRTC) * 4));
						*branchRTC_Low = PPC_BLT((u32)((emitPtr - branchRTC_Low) * 4));
					}

					// 2. Load Page Pointer and Memory Mask
					*emitPtr++ = PPC_RLWINM(PPC_R11, PPC_R11, 2, 0, 29);    // R11 = Bank * 4
					*emitPtr++ = PPC_LWZX(PPC_R10, PPC_R30_TABLE, PPC_R11); // R10 = readPages[bank]
					*emitPtr++ = PPC_ADDI(PPC_R11, PPC_R11, 1024);          // R11 = Bank * 4 + 1024
					*emitPtr++ = PPC_LWZX(PPC_R11, PPC_R30_TABLE, PPC_R11); // R11 = readMasks[bank]

					// 3. UNIVERSAL NULL POINTER GUARD
					*emitPtr++ = PPC_CMPWI(0, PPC_R10, 0);
					u32* branchNullToBailout = emitPtr++;
					RegisterBailout(branchNullToBailout, COND_BEQ, currentPC, chunkStaticCycles);

					// Evaluate SMC Guard on UNMASKED Effective Address
					if (isMemStore) {
						EmitSMCWriteCheck(PPC_R12, PPC_R12);
					}

					*emitPtr++ = PPC_AND(PPC_R12, PPC_R12, PPC_R11);

					// Alignment
					if (accessType == 4) {
						*emitPtr++ = PPC_RLWINM(PPC_R9, PPC_R12, 3, 27, 28); // R9 = (R12 & 3) * 8 (Extract rotation)
						*emitPtr++ = PPC_RLWINM(PPC_R12, PPC_R12, 0, 0, 29); // Clear bits 30-31 (Word align)
					} else if (accessType == 2) {
						*emitPtr++ = PPC_RLWINM(PPC_R12, PPC_R12, 0, 0, 30); // Clear bit 31 (Halfword align)
					}

					// 4.5 RUNTIME DATA-ACCESS CYCLE LOOKUP (safe path only - every guard
					// above has already passed by this point, so R3 is correctly left
					// untouched on every bailout path). Mirrors dataTicksAccess32/16:
					// word accesses use memoryWait32[], byte/halfword share memoryWait[].
					// The bank isn't known until runtime here (unlike Format 6's
					// PC-relative case), so this has to be an emitted table lookup
					// rather than a compile-time constant.

					u8* dataTicksTable = memoryWait;
					if (accessType == 4) dataTicksTable = memoryWait32;

					*emitPtr++ = PPC_LIS(PPC_R11, ((u32)dataTicksTable) >> 16);
					*emitPtr++ = PPC_ORI(PPC_R11, PPC_R11, ((u32)dataTicksTable) & 0xFFFF);
					*emitPtr++ = PPC_LBZX(PPC_R11, PPC_R7, PPC_R11); // EA = R7 + R11
					*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R11);
					EmitSingleAccessRecharge(emitPtr, PPC_R7, PPC_R11, PPC_R8);

					// 5. Execute Memory Load or Store Instruction
					if (isMemLoad) {
						u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask);
						if (accessType == 4) {
							*emitPtr++ = PPC_LWBRX(hostRd, PPC_R10, PPC_R12);
							*emitPtr++ = PPC_LI(PPC_R11, 32);
							*emitPtr++ = PPC_SUBF(PPC_R9, PPC_R9, PPC_R11);        // R9 = 32 - R9
							*emitPtr++ = PPC_RLWNM(hostRd, hostRd, PPC_R9, 0, 31); // Rotate left by (32 - R9)
						}
						else if (accessType == 2) {
							*emitPtr++ = PPC_LHBRX(hostRd, PPC_R10, PPC_R12);
							if (isSignExtended) *emitPtr++ = PPC_EXTSH(hostRd, hostRd);
						}
						else {
							*emitPtr++ = PPC_LBZX(hostRd, PPC_R10, PPC_R12);
							if (isSignExtended) *emitPtr++ = PPC_EXTSB(hostRd, hostRd);
						}
					} else {
						u32 hostRd = ReadGBAReg(rd, emitPtr, lockedMask);
						if (accessType == 4) *emitPtr++ = PPC_STWBRX(hostRd, PPC_R10, PPC_R12);
						else if (accessType == 2) *emitPtr++ = PPC_STHBRX(hostRd, PPC_R10, PPC_R12);
						else *emitPtr++ = PPC_STBZX(hostRd, PPC_R10, PPC_R12);
					}
					// Non-sequential table for the code-fetch component: a data-bus access
					// disrupts the prefetch pipeline, so the interpreter's real formula
					// (thumb68 etc: `dataTicksAccess32(address) + codeTicksAccess16(armNextPC) + 2/3`)
					// always pays the non-sequential cost for the instruction after a memory op.
					// Add base execution cost + data access penalty delta (N-Cycle vs S-Cycle)
					// Advance static cycles and prepay the sequential fetch cost
					AddCost((2 + isMemLoad) + STATIC_CODE_TICKS_SEQ16(currentPC));
					EmitDynamicNCyclePenalty(emitPtr, currentPC + 2);
				}
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Format 11: SP-relative Load/Store (LDR/STR Rd, [SP, #imm])
			// Covers: 0x9000 - 0x9FFF
			// -----------------------------------------------------------------
			case 18: case 19: {
				EnsureArenaAllocated();
				EmitEagerStateFlush();

				// SP-relative loads/stores also break the prefetch stream!
				EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles, chunkStartPC);
				ResetChunkTracking(currentPC);

				u8 isLoad = (opcode >> 11) & 0x01;
				u8 rd     = (opcode >> 8) & 0x07;
				u32 offset = (opcode & 0xFF) << 2;

				// 1. Lazily allocate SP (GBA R13) and Calculate Target Address in PPC_R12
				u32 hostSp = ReadGBAReg(13, emitPtr, lockedMask);
				if (offset == 0) {
					*emitPtr++ = PPC_OR(PPC_R12, hostSp, hostSp);
				} else {
					*emitPtr++ = PPC_ADDI(PPC_R12, hostSp, offset);
				}

				// 2. Bank Guard Check: Check if EA is in EWRAM (0x02) or IWRAM (0x03)
				// (EA >> 25) == 1 is true IF AND ONLY IF bank is 2 or 3.
				*emitPtr++ = PPC_RLWINM(PPC_R11, PPC_R12, 7, 25, 31); // R11 = EA >> 25
				*emitPtr++ = PPC_CMPWI(0, PPC_R11, 1);

				u32* branchGuard = emitPtr++;
				RegisterBailout(branchGuard, COND_BNE, currentPC, chunkStaticCycles);

				// 3. Host Address Translation
				*emitPtr++ = PPC_RLWINM(PPC_R11, PPC_R12, 8, 24, 31); // R11 = bank (EA >> 24)
				// Stash the bank in R7 before R11 gets turned into a table index
				*emitPtr++ = PPC_OR(PPC_R7, PPC_R11, PPC_R11);
				*emitPtr++ = PPC_RLWINM(PPC_R11, PPC_R11, 2, 0, 29);    // R11 = bank * 4
				*emitPtr++ = PPC_LWZX(PPC_R10, PPC_R30_TABLE, PPC_R11); // R10 = readPages[bank]
				*emitPtr++ = PPC_ADDI(PPC_R11, PPC_R11, 1024);          // Offset to masks array
				*emitPtr++ = PPC_LWZX(PPC_R11, PPC_R30_TABLE, PPC_R11); // R11 = readMasks[bank]

				// Evaluate SMC Guard on UNMASKED Effective Address
				if (!isLoad) {
					EmitSMCWriteCheck(PPC_R12, PPC_R12);
				}

				*emitPtr++ = PPC_AND(PPC_R12, PPC_R12, PPC_R11);       // R12 = EA & mask

				// Alignment Fix - SP-relative ops are always Word (32-bit) accesses
				*emitPtr++ = PPC_RLWINM(PPC_R9, PPC_R12, 3, 27, 28);   // R9 = (R12 & 3) * 8 (Extract rotation)
				*emitPtr++ = PPC_RLWINM(PPC_R12, PPC_R12, 0, 0, 29);   // Clear bits 30-31

				// 3.5 RUNTIME DATA-ACCESS CYCLE LOOKUP (safe path only - the guard
				// above has already passed by this point). Always a 32-bit access,
				// so always memoryWait32[] - matches thumb90/thumb98's
				// dataTicksAccess32(address). The bank is fixed to 2 or 3 by the
				// guard, but not known at compile time (SP is a runtime value).
				*emitPtr++ = PPC_LIS(PPC_R11, ((u32)memoryWait32) >> 16);
				*emitPtr++ = PPC_ORI(PPC_R11, PPC_R11, ((u32)memoryWait32) & 0xFFFF);
				*emitPtr++ = PPC_LBZX(PPC_R11, PPC_R7, PPC_R11); // Safe: rA=R7
				*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R11);
				EmitSingleAccessRecharge(emitPtr, PPC_R7, PPC_R11, PPC_R8);

				// 4. Endian-Correct Load or Store (Lazy Register Execution)
				if (isLoad) {
					u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask); // Full overwrite bypasses read
					*emitPtr++ = PPC_LWBRX(hostRd, PPC_R10, PPC_R12);
					*emitPtr++ = PPC_LI(PPC_R11, 32);
					*emitPtr++ = PPC_SUBF(PPC_R9, PPC_R9, PPC_R11);        // R9 = 32 - R9
					*emitPtr++ = PPC_RLWNM(hostRd, hostRd, PPC_R9, 0, 31); // Rotate left by (32 - R9)
				} else {
					u32 hostRd = ReadGBAReg(rd, emitPtr, lockedMask);
					*emitPtr++ = PPC_STWBRX(hostRd, PPC_R10, PPC_R12);
				}

				// thumb90 (STR): dataTicksAccess32(address) + codeTicksAccess16(armNextPC) + 2
				// thumb98 (LDR): 3 + dataTicksAccess32(address) + codeTicksAccess16(armNextPC)
				AddCost((2 + isLoad) + STATIC_CODE_TICKS_SEQ16(currentPC));
				EmitDynamicNCyclePenalty(emitPtr, currentPC + 2);
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Format 12: Add to PC/SP (ADD Rd, PC, #Imm / ADD Rd, SP, #Imm)
			// Covers: 0xA000 - 0xAFFF
			// -----------------------------------------------------------------
			case 20: case 21: {
				EnsureArenaAllocated();

				u8 rd = (opcode >> 8) & 0x07;
				u32 imm = (opcode & 0xFF) << 2;
				bool useSP = (opcode & 0x0800) != 0;
				u32 hostSp = 0;
				if (useSP) {
					hostSp = ReadGBAReg(13, emitPtr, lockedMask); // always read before write
				}

				// LAZY REGISTERS: Fully overwrites Rd, bypassing the memory read
				u32 hostRd = WriteGBAReg(rd, emitPtr, true, lockedMask);

				if (useSP) {
					// ADD Rd, SP, #Imm
					*emitPtr++ = PPC_ADDI(hostRd, hostSp, imm);
				} else {
					// ADD Rd, PC, #Imm
					// ARM dictates the PC is (currentPC + 4) forced to word alignment (clear lower 2 bits)
					u32 pcVal = (currentPC + 4) & ~3;
					u32 targetVal = pcVal + imm;

					// Bake the static PC-relative calculation directly into native instructions
					if ((targetVal & 0xFFFF0000) == 0) {
						*emitPtr++ = PPC_LI(hostRd, targetVal);
					} else {
						*emitPtr++ = PPC_LIS(hostRd, targetVal >> 16);
						if (targetVal & 0xFFFF) {
							*emitPtr++ = PPC_ORI(hostRd, hostRd, targetVal & 0xFFFF);
						}
					}
				}

				// Format 12 does not modify condition flags.
				// Matches thumbA0/thumbA8: clockTicks = 1 + codeTicksAccess16(armNextPC);
				AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Formats 13 & 14: SP-relative Add / Subtract AND PUSH/POP
			// Covers: 0xB000 - 0xBFFF
			// -----------------------------------------------------------------
			case 22: case 23: {
				if ((opcode & 0xFF00) == 0xB000) {
					// THUMB Format 13 - SP-relative Add / Subtract (ADD/SUB SP, #Imm)
					EnsureArenaAllocated();
					u32 offset = (opcode & 0x7F) << 2;
					bool isSub = (opcode & 0x0080) != 0;

					// LAZY REGISTERS: Load SP natively, mark as modified for the write-back
					// 'false' means we need the current value before overwriting
					u32 hostSp = WriteGBAReg(13, emitPtr, false, lockedMask);

					// Safely execute math using Broadway's immediate addition
					// (hostSp is guaranteed by our allocator to be R15-R28)
					if (isSub) {
						*emitPtr++ = PPC_ADDI(hostSp, hostSp, -offset);
					} else {
						*emitPtr++ = PPC_ADDI(hostSp, hostSp, offset);
					}

					// Format 13 does NOT update condition flags.
					// Matches thumbB0: clockTicks = 1 + codeTicksAccess16(armNextPC);
					AddCost(STATIC_CODE_TICKS_SEQ16(currentPC) + 1);
				}
				// THUMB Format 14 - PUSH / POP
				else if ((opcode & 0xF600) == 0xB400) {
					bool isPop = (opcode & 0x0800) != 0;
					bool Rbit = (opcode & 0x0100) != 0;
					u8 regList = opcode & 0xFF;

					int numRegs = 0;
					for (int i = 0; i < 8; i++) if (regList & (1 << i)) numRegs++;
					if (Rbit) numRegs++;

					if (numRegs == 0) {
						endBlock = true;
						JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_PUSH_POP_REGS);
						break;
					}

					EnsureArenaAllocated();

					EmitEagerStateFlush();

					EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles, chunkStartPC);
					ResetChunkTracking(currentPC);

					// LAZY REGISTERS: Stage SP natively into R12
					u32 hostSp = WriteGBAReg(13, emitPtr, false, lockedMask); // Reads and marks dirty

					if (!isPop) {
						// PUSH: Decrement SP first. PPC_ADDI handles negative offsets.
						*emitPtr++ = PPC_ADDI(hostSp, hostSp, -numRegs * 4);
						*emitPtr++ = PPC_OR(PPC_R12, hostSp, hostSp);
					} else {
						// POP: Use SP as base address directly.
						*emitPtr++ = PPC_OR(PPC_R12, hostSp, hostSp);
					}

					// Alignment Fix - Base execution alignment (Enforce 32-bit word alignment for the memory loop)
					*emitPtr++ = PPC_RLWINM(PPC_R12, PPC_R12, 0, 0, 29);

					// 1. Extract Memory Bank (R12 >> 24)
					*emitPtr++ = PPC_SRWI(PPC_R11, PPC_R12, 24);
					// Stash the bank safely in R7
					*emitPtr++ = PPC_RLWINM(PPC_R7, PPC_R11, 0, 28, 31); // R7 = R11 & 15

					if (!isPop) {
						// STORE STRICT GUARD: Only Banks 2 & 3 (WRAM) allowed
						// Branchless check: (Bank & ~1) == 2
						*emitPtr++ = PPC_RLWINM(PPC_R8, PPC_R11, 0, 0, 30); // R8 = Bank & 0xFFFFFFFE
						*emitPtr++ = PPC_CMPWI(0, PPC_R8, 2);
						u32* branchGuard1 = emitPtr++;
						RegisterBailout(branchGuard1, COND_BNE, currentPC, chunkStaticCycles);
					} else {
						// LOAD GUARD: Allow WRAM and ROM. Block BIOS (0), MMIO/VRAM/Palette (4-7), and EEPROM/SRAM (>= 0x0D)
						*emitPtr++ = PPC_CMPWI(0, PPC_R11, 0);
						u32* branchGuard3 = emitPtr++;
						RegisterBailout(branchGuard3, COND_BEQ, currentPC, chunkStaticCycles);

						*emitPtr++ = PPC_RLWINM(PPC_R10, PPC_R11, 30, 31, 31); // R10 = Bank >> 2
						*emitPtr++ = PPC_CMPWI(0, PPC_R10, 1);
						u32* branchGuard1 = emitPtr++;
						RegisterBailout(branchGuard1, COND_BEQ, currentPC, chunkStaticCycles);

						*emitPtr++ = PPC_CMPWI(0, PPC_R11, 13); // EEPROM BLOCK
						u32* branchGuard2 = emitPtr++;
						RegisterBailout(branchGuard2, COND_BGE, currentPC, chunkStaticCycles);
					}

					// 2. Load Page Pointer AND Mask immediately (R8 and R9 are now free scratches)
					*emitPtr++ = PPC_RLWINM(PPC_R8, PPC_R7, 2, 0, 29);      // R8 = Bank * 4
					*emitPtr++ = PPC_LWZX(PPC_R10, PPC_R30_TABLE, PPC_R8);  // R10 = readPages[bank]
					*emitPtr++ = PPC_ADDI(PPC_R8, PPC_R8, 1024);            // R8 = Offset to masks array
					*emitPtr++ = PPC_LWZX(PPC_R11, PPC_R30_TABLE, PPC_R8);  // R11 = readMasks[bank]

					// 3. Null Pointer Guard
					*emitPtr++ = PPC_CMPWI(0, PPC_R10, 0);
					u32* branchNullToBailout = emitPtr++;
					RegisterBailout(branchNullToBailout, COND_BEQ, currentPC, chunkStaticCycles);

					// Branchless busPrefetch evaluation
					u32 enableAddr = (u32)&busPrefetchEnable;
					*emitPtr++ = PPC_LIS(PPC_R8, enableAddr >> 16);
					*emitPtr++ = PPC_ORI(PPC_R8, PPC_R8, enableAddr & 0xFFFF);
					*emitPtr++ = PPC_LBZ(PPC_R8, PPC_R8, 0); // R8 = busPrefetchEnable
					*emitPtr++ = PPC_CNTLZW(PPC_R4, PPC_R5); // R4 = hardware clz(R5)
					*emitPtr++ = PPC_SRWI(PPC_R4, PPC_R4, 5); // R4 = (R5 == 0) ? 1 : 0
					*emitPtr++ = PPC_AND(PPC_R8, PPC_R8, PPC_R4); // R8 = busPrefetch flag

					// 3.5 RUNTIME DATA-ACCESS CYCLE LOOKUP (safe path only).
					*emitPtr++ = PPC_LIS(PPC_R9, ((u32)memoryWait32) >> 16);
					*emitPtr++ = PPC_ORI(PPC_R9, PPC_R9, ((u32)memoryWait32) & 0xFFFF);
					*emitPtr++ = PPC_LBZX(PPC_R9, PPC_R7, PPC_R9); // R9 = nWait

					*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R9);
					EmitPrefetchDataWait(emitPtr, PPC_R7, PPC_R9, PPC_R8, PPC_R4, currentPC, 1); // leading register

					if (numRegs > 1) {
						*emitPtr++ = PPC_LIS(PPC_R9, ((u32)memoryWaitSeq32) >> 16);
						*emitPtr++ = PPC_ORI(PPC_R9, PPC_R9, ((u32)memoryWaitSeq32) & 0xFFFF);
						*emitPtr++ = PPC_LBZX(PPC_R9, PPC_R7, PPC_R9); // R9 = sWait

						// Pass raw sWait to EmitPrefetchDataWait BEFORE multiplying it for R3!
						EmitPrefetchDataWait(emitPtr, PPC_R7, PPC_R9, PPC_R8, PPC_R4, currentPC, numRegs - 1); // trailing seq run

						if ((numRegs - 1) > 1) {
							*emitPtr++ = PPC_MULLI(PPC_R9, PPC_R9, numRegs - 1); // R9 = sWait * (numRegs - 1)
						}

						*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R9);
					}

					// Construct R11 as the Mask before moving onto SMC checks
					*emitPtr++ = PPC_RLWINM(PPC_R11, PPC_R7, 2, 0, 29);     // R11 = Bank * 4
					*emitPtr++ = PPC_ADDI(PPC_R11, PPC_R11, 1024);          // Offset to masks array
					*emitPtr++ = PPC_LWZX(PPC_R11, PPC_R30_TABLE, PPC_R11); // R11 = readMasks[bank]

					if (!isPop) {
						EmitSMCWriteCheck(PPC_R12, PPC_R12); // Check PUSH writes against compiled page flags
						// PUSH can span across 1KB page boundaries. Check the end address too
						u32 endOffset = (numRegs - 1) * 4;
						if (endOffset > 0) {
							*emitPtr++ = PPC_ADDI(PPC_R31, PPC_R12, endOffset); // R31 = end EA
							EmitSMCWriteCheck(PPC_R31, PPC_R12); // Check end EA, report base R12
						}
					}

					// 4. Memory Operations Loop
					for (int i = 0; i < 8; i++) {
						if (regList & (1 << i)) {
							*emitPtr++ = PPC_AND(PPC_R7, PPC_R12, PPC_R11); // Apply Mask to R7
							if (isPop) {
								u32 hostRd = WriteGBAReg(i, emitPtr, true, lockedMask);
								*emitPtr++ = PPC_LWBRX(hostRd, PPC_R10, PPC_R7);
							} else {
								u32 hostRs = ReadGBAReg(i, emitPtr, lockedMask);
								*emitPtr++ = PPC_STWBRX(hostRs, PPC_R10, PPC_R7);
							}
							*emitPtr++ = PPC_ADDI(PPC_R12, PPC_R12, 4); // Advance 4 bytes
						}
					}
					if (Rbit) {
						*emitPtr++ = PPC_AND(PPC_R7, PPC_R12, PPC_R11);
						if (isPop) {
							*emitPtr++ = PPC_LWBRX(PPC_R12, PPC_R10, PPC_R7); // POP PC into R12 scratch

							// NOTE: unlike BX, POP {Rlist,PC} does NOT interwork on the GBA's ARM7TDMI
							// (ARMv4T). thumbBD in GBA-thumb.cpp unconditionally does
							// `reg[15].I = (CPUReadMemory(address) & 0xFFFFFFFE)` and always calls
							// THUMB_PREFETCH -- bit 0 of the popped value is discarded, never inspected.
							// There's no ARM-mode case to guard here
						} else {
							u32 hostLr = ReadGBAReg(14, emitPtr, lockedMask);
							*emitPtr++ = PPC_STWBRX(hostLr, PPC_R10, PPC_R7); // PUSH LR (GBA R14)
						}
					}

					// 5. Update SP (POP only)
					if (isPop) {
						// Safely re-fetch the current physical location of SP in case the LRU evicted it mid-loop
						u32 currentHostSp = WriteGBAReg(13, emitPtr, false, lockedMask);
						*emitPtr++ = PPC_ADDI(currentHostSp, currentHostSp, numRegs * 4);
					}

					// 6. Branch out
					if (isPop && Rbit) {
						// POP PC: We must exit the block dynamically

						// PIPELINE SYNC: Dynamic branch forces a pipeline flush (+3 cycles)
						// Extract PC into R4 BEFORE flushing, as FlushDirtyFlags clobbers R12
						*emitPtr++ = PPC_RLWINM(PPC_R4, PPC_R12, 0, 0, 30); // R4 = TargetPC & ~1

						// We're leaving the block, so perform final sync for any newly dirtied registers
						FlushDirtyFlags(emitPtr);
						FlushDirtyRegisters(emitPtr);

						// Synchronize outResult metadata before returning to C++ host
						EmitResultMetadata(emitPtr, instrCount + 1, 0);

						// PIPELINE SYNC: Sync the chunk FIRST (Base memory loop cost is numRegs + 3)
						blockCostEstimate += numRegs + 3;
						EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles + numRegs + 3, chunkStartPC);
						*emitPtr++ = PPC_LI(PPC_R5, 0); // POP PC flushes buffer BEFORE fetch costs!

						// 1. Extract Target Bank into R8: R8 = (R4 >> 24) & 15
						*emitPtr++ = PPC_RLWINM(PPC_R8, PPC_R4, 24, 28, 31);

						// 2. Fetch N-Cycle (Non-Sequential) Waitstate for Target
						*emitPtr++ = PPC_LIS(PPC_R9, ((u32)memoryWait) >> 16);
						*emitPtr++ = PPC_ORI(PPC_R9, PPC_R9, ((u32)memoryWait) & 0xFFFF);
						*emitPtr++ = PPC_LBZX(PPC_R10, PPC_R9, PPC_R8); // R10 = W_Ntarget

						// 3. Fetch S-Cycle (Sequential) Waitstate for Target
						*emitPtr++ = PPC_LIS(PPC_R9, ((u32)memoryWaitSeq) >> 16);
						*emitPtr++ = PPC_ORI(PPC_R9, PPC_R9, ((u32)memoryWaitSeq) & 0xFFFF);
						*emitPtr++ = PPC_LBZX(PPC_R11, PPC_R9, PPC_R8); // R11 = W_Starget

						// 4. Add dynamic waitstates to cycle accumulator
						*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R10); // + 1N
						*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R11); // + 1S

						// Do NOT call linkerStubAddress. Return to C++ host instead.
						s32 returnOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
						*emitPtr++ = PPC_B(returnOffset);

						endBlock = true;
					} else if (isPop && !Rbit) {
					    // POP {Rlist}: thumbBC ends with `clockTicks += 2 + codeTicksAccess16(...)`.
					    AddCost(numRegs + 2 + STATIC_CODE_TICKS_SEQ16(currentPC));
					} else if (!(isPop && Rbit)) {
					    // PUSH {Rlist} / PUSH {Rlist, LR}: thumbB4/B5 end with
					    // `clockTicks += 1 + codeTicksAccess16(armNextPC)`. The flat "+1" was already
					    // here, but codeTicksAccess16()'s own cost -- the next-opcode fetch, forced
					    // non-sequential by PUSH's internal (I) cycle -- was missing outright. Bake
					    // the S8 baseline in here, same as POP, and let EmitDynamicNCyclePenalty
					    // below upgrade it to N8 at runtime when R5 says it's actually a cold miss.
					    AddCost(numRegs + 1 + STATIC_CODE_TICKS_SEQ16(currentPC));
					}

					// Dynamic N-Cycle Penalty Check: upgrades the S8 baseline above to N8 when the
					// live prefetch state (R5) indicates a miss, mirroring codeTicksAccess16()
					// exactly. Applies to POP {Rlist} AND PUSH (both variants) -- POP {Rlist, PC}
					// already emitted its own dynamic exit earlier and never reaches this point.
					if (!(isPop && Rbit)) {
					    EmitDynamicNCyclePenalty(emitPtr, currentPC + 2);
					}
					// (POP {Rlist, PC} already emitted its own exit above and always ends
					// the block there, so it never reaches this trailing accumulation.)
				}
				else {
					endBlock = true;
					JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_FMT14_UNSUPPORTED_OPCODE);
				}
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Format 15: Multiple Load/Store (LDMIA / STMIA)
			// Covers: 0xC000 - 0xCFFF
			// -----------------------------------------------------------------
			case 24: case 25: {
				bool isLoad = (opcode & 0x0800) != 0;
				u8 rb = (opcode >> 8) & 0x07;
				u8 regList = opcode & 0xFF;

				int numRegs = 0;
				for (int i = 0; i < 8; i++) if (regList & (1 << i)) numRegs++;

				if (numRegs == 0) {
					endBlock = true;
					JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_LDMIA_STMIA_REGS);
					break;
				}

				EnsureArenaAllocated();
				EmitEagerStateFlush();
				EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles, chunkStartPC);
				ResetChunkTracking(currentPC);

				// Stage Base Address natively into R12
				u32 hostRb = ReadGBAReg(rb, emitPtr, lockedMask);
				*emitPtr++ = PPC_OR(PPC_R12, hostRb, hostRb);

				// Alignment Fix
				*emitPtr++ = PPC_RLWINM(PPC_R12, PPC_R12, 0, 0, 29); // Enforce 32-bit word alignment on base

				// 1. Extract Memory Bank (R12 >> 24)
				*emitPtr++ = PPC_SRWI(PPC_R11, PPC_R12, 24);
				*emitPtr++ = PPC_RLWINM(PPC_R7, PPC_R11, 0, 28, 31); // R7 = R11 & 15

				if (!isLoad) {
					// STORE STRICT GUARD: Only Banks 2 & 3 (WRAM) allowed
					// Branchless check: (Bank & ~1) == 2
					*emitPtr++ = PPC_RLWINM(PPC_R8, PPC_R11, 0, 0, 30); // R8 = Bank & 0xFFFFFFFE
					*emitPtr++ = PPC_CMPWI(0, PPC_R8, 2);
					u32* branchGuard1 = emitPtr++;
					RegisterBailout(branchGuard1, COND_BNE, currentPC, chunkStaticCycles);
				} else {
					// LDMIA GUARD: Allow WRAM and ROM. Block BIOS (0), MMIO/VRAM/Palette (4-7), and EEPROM/SRAM (>= 0x0D)
					*emitPtr++ = PPC_CMPWI(0, PPC_R11, 0);
					u32* branchGuard3 = emitPtr++;
					RegisterBailout(branchGuard3, COND_BEQ, currentPC, chunkStaticCycles);

					*emitPtr++ = PPC_RLWINM(PPC_R10, PPC_R11, 30, 31, 31); // R10 = Bank >> 2
					*emitPtr++ = PPC_CMPWI(0, PPC_R10, 1);
					u32* branchGuard1 = emitPtr++;
					RegisterBailout(branchGuard1, COND_BEQ, currentPC, chunkStaticCycles);

					*emitPtr++ = PPC_CMPWI(0, PPC_R11, 13); // EEPROM BLOCK
					u32* branchGuard2 = emitPtr++;
					RegisterBailout(branchGuard2, COND_BGE, currentPC, chunkStaticCycles);
				}

				// 2. Load Page Pointer and Mask
				*emitPtr++ = PPC_RLWINM(PPC_R11, PPC_R11, 2, 0, 29);    // R11 = Bank * 4
				*emitPtr++ = PPC_LWZX(PPC_R10, PPC_R30_TABLE, PPC_R11); // R10 = readPages[bank]
				*emitPtr++ = PPC_ADDI(PPC_R11, PPC_R11, 1024);          // Offset to masks array
				*emitPtr++ = PPC_LWZX(PPC_R11, PPC_R30_TABLE, PPC_R11); // R11 = readMasks[bank]

				// 3. Null Pointer Guard
				*emitPtr++ = PPC_CMPWI(0, PPC_R10, 0);
				u32* branchNullToBailout = emitPtr++;
				RegisterBailout(branchNullToBailout, COND_BEQ, currentPC, chunkStaticCycles);

				// Branchless busPrefetch evaluation
				u32 enableAddr = (u32)&busPrefetchEnable;
				*emitPtr++ = PPC_LIS(PPC_R8, enableAddr >> 16);
				*emitPtr++ = PPC_ORI(PPC_R8, PPC_R8, enableAddr & 0xFFFF);
				*emitPtr++ = PPC_LBZ(PPC_R8, PPC_R8, 0); // R8 = busPrefetchEnable
				*emitPtr++ = PPC_CNTLZW(PPC_R4, PPC_R5); // R4 = hardware clz(R5)
				*emitPtr++ = PPC_SRWI(PPC_R4, PPC_R4, 5); // R4 = (R5 == 0) ? 1 : 0
				*emitPtr++ = PPC_AND(PPC_R8, PPC_R8, PPC_R4); // R8 = busPrefetch flag

				// 3.5 RUNTIME DATA-ACCESS CYCLE LOOKUP (safe path only).
				*emitPtr++ = PPC_LIS(PPC_R9, ((u32)memoryWait32) >> 16);
				*emitPtr++ = PPC_ORI(PPC_R9, PPC_R9, ((u32)memoryWait32) & 0xFFFF);
				*emitPtr++ = PPC_LBZX(PPC_R9, PPC_R7, PPC_R9); // R9 = nWait

				*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R9);
				EmitPrefetchDataWait(emitPtr, PPC_R7, PPC_R9, PPC_R8, PPC_R4, currentPC, 1); // leading register

				if (numRegs > 1) {
					*emitPtr++ = PPC_LIS(PPC_R9, ((u32)memoryWaitSeq32) >> 16);
					*emitPtr++ = PPC_ORI(PPC_R9, PPC_R9, ((u32)memoryWaitSeq32) & 0xFFFF);
					*emitPtr++ = PPC_LBZX(PPC_R9, PPC_R7, PPC_R9); // R9 = sWait

					// Pass raw sWait to EmitPrefetchDataWait BEFORE multiplying it for R3
					EmitPrefetchDataWait(emitPtr, PPC_R7, PPC_R9, PPC_R8, PPC_R4, currentPC, numRegs - 1); // trailing seq run

					if ((numRegs - 1) > 1) {
						*emitPtr++ = PPC_MULLI(PPC_R9, PPC_R9, numRegs - 1); // R9 = sWait * (numRegs - 1)
					}

					*emitPtr++ = PPC_ADD(PPC_R3, PPC_R3, PPC_R9);
				}

				if (!isLoad) {
					EmitSMCWriteCheck(PPC_R12, PPC_R12); // SMC WRITE CHECK: STMIA writes multiple registers to memory
					// STMIA can span across 1KB page boundaries. Check the end address too
					u32 endOffset = (numRegs - 1) * 4;
					if (endOffset > 0) {
						*emitPtr++ = PPC_ADDI(PPC_R31, PPC_R12, endOffset); // R31 = end EA
						EmitSMCWriteCheck(PPC_R31, PPC_R12); // Check end EA, report base R12
					}
				}

				// 4. Memory Operations Loop
				bool firstRegStored = false;
				for (int i = 0; i < 8; i++) {
					if (regList & (1 << i)) {
						*emitPtr++ = PPC_AND(PPC_R4, PPC_R12, PPC_R11); // Apply Mask
						if (isLoad) {
							u32 hostRd = WriteGBAReg(i, emitPtr, true, lockedMask);
							*emitPtr++ = PPC_LWBRX(hostRd, PPC_R10, PPC_R4);
						} else {
							u32 hostRs = ReadGBAReg(i, emitPtr, lockedMask);
							*emitPtr++ = PPC_STWBRX(hostRs, PPC_R10, PPC_R4);

							// For STMIA, update the base register immediately after the first store!
							// If Rb is in the list and stored later, it correctly fetches the NEW (writeback) value.
							if (!firstRegStored) {
								u32 hostRbWB = WriteGBAReg(rb, emitPtr, false, lockedMask);
								*emitPtr++ = PPC_ADDI(hostRbWB, hostRbWB, numRegs * 4);
								firstRegStored = true;
							}
						}
						*emitPtr++ = PPC_ADDI(PPC_R12, PPC_R12, 4); // ADVANCE R12 DIRECTLY
					}
				}

				// 5. Writeback to Base Register (Rn)
				// ARM protocol: If Rb is in the load list, the loaded value overrides writeback.
				// For STMIA, the writeback is handled inside the loop to accurately emulate hardware.
				if (isLoad) {
					bool writeback = true;
					if (regList & (1 << rb)) writeback = false;

					if (writeback) {
						u32 hostRbWB = WriteGBAReg(rb, emitPtr, false, lockedMask);
						*emitPtr++ = PPC_ADDI(hostRbWB, hostRbWB, numRegs * 4);
					}
				}

				// thumbC0 (STMIA) / thumbC8 (LDMIA) -- verified against the current GBA-thumb.cpp --
				// both use `clockTicks += (1 or 2) + codeTicksAccess16(armNextPC)`. That's a +=, same
				// as PUSH/POP: THUMB_STM_REG/THUMB_LDM_REG's per-register "+1 + dataTick" survives
				// (data ticks already accumulated into R3 above); only "+ numRegs" was missing here,
				// same bug as PUSH/POP before that fix. Code-fetch cost is handled the same way as
				// PUSH/POP, via EmitDynamicNCyclePenalty below -- not baked into this constant.
				AddCost(numRegs + (1 + isLoad) + STATIC_CODE_TICKS_SEQ16(currentPC));
				EmitDynamicNCyclePenalty(emitPtr, currentPC + 2);
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Format 16: Conditional Branches (Bcc)
			// Covers: 0xD000 - 0xDFFF
			// -----------------------------------------------------------------
			case 26: case 27: {
				if ((opcode & 0x0F00) != 0x0F00) { // Protects against SWI (0xDF00)
					u8 cond = (opcode >> 8) & 0x0F;
					s8 offset = (s8)(opcode & 0xFF);
					u32 targetPC = currentPC + 4 + (offset << 1);

					bool supported = false;
					bool isComposite = false;
					bool branchIfSet = false;
					u32 flagReg = 0;
					u8 fN, fZ, fC, fV;

					// Ensure the arena is mapped BEFORE requesting lazy flags!
					EnsureArenaAllocated();

					// Map native PowerPC hardware registers to GBA condition flags
					switch (cond) {
						case 0x0: flagReg = ReadFlag(FLAG_Z, emitPtr, PPC_R12); branchIfSet = true;  supported = true; break; // EQ (Z==1)
						case 0x1: flagReg = ReadFlag(FLAG_Z, emitPtr, PPC_R12); branchIfSet = false; supported = true; break; // NE (Z==0)
						case 0x2: flagReg = ReadFlag(FLAG_C, emitPtr, PPC_R12); branchIfSet = true;  supported = true; break; // CS (C==1)
						case 0x3: flagReg = ReadFlag(FLAG_C, emitPtr, PPC_R12); branchIfSet = false; supported = true; break; // CC (C==0)
						case 0x4: flagReg = ReadFlag(FLAG_N, emitPtr, PPC_R12); branchIfSet = true;  supported = true; break; // MI (N==1)
						case 0x5: flagReg = ReadFlag(FLAG_N, emitPtr, PPC_R12); branchIfSet = false; supported = true; break; // PL (N==0)
						case 0x6: flagReg = ReadFlag(FLAG_V, emitPtr, PPC_R12); branchIfSet = true;  supported = true; break; // VS (V==1)
						case 0x7: flagReg = ReadFlag(FLAG_V, emitPtr, PPC_R12); branchIfSet = false; supported = true; break; // VC (V==0)
						case 0x8: isComposite = true; branchIfSet = true;  supported = true; break;  // HI (C==1 & Z==0)
						case 0x9: isComposite = true; branchIfSet = false; supported = true; break;  // LS (C==0 | Z==1)
						case 0xA: isComposite = true; branchIfSet = true;  supported = true; break;  // GE (N==V)
						case 0xB: isComposite = true; branchIfSet = false; supported = true; break;  // LT (N!=V)
						case 0xC: isComposite = true; branchIfSet = true;  supported = true; break;  // GT (Z==0 & N==V)
						case 0xD: isComposite = true; branchIfSet = false; supported = true; break;  // LE (Z==1 | N!=V)
					}

					if (supported) {
						u32* branchSkipTruePath = nullptr;
						bool branchIfZero = false;

						if (!isComposite) {
							// If branchIfSet == true, we skip the True Path when Flag == 0 (Equal to 0)
							// If branchIfSet == false, we skip the True Path when Flag == 1 (Not Equal to 0)
							*emitPtr++ = PPC_CMPWI(0, flagReg, 0);
							branchSkipTruePath = emitPtr;
							if (branchIfSet) *emitPtr++ = PPC_BEQ(0);
							else             *emitPtr++ = PPC_BNE(0);
						} else {
							if (cond == 0x8 || cond == 0x9) {
								// HI takes branch if (C & ~Z) == 1. LS takes branch if (C & ~Z) == 0.
								// C and Z must land in distinct registers since both are live at once.
								fC = ReadFlag(FLAG_C, emitPtr, PPC_R10);
								fZ = ReadFlag(FLAG_Z, emitPtr, PPC_R12);
								*emitPtr++ = PPC_ANDC(PPC_R11, fC, fZ);
								branchIfZero = (cond == 0x9); // LS
							} else if (cond == 0xA || cond == 0xB) {
								// GE takes branch if (N ^ V) == 0. LT takes branch if (N ^ V) != 0.
								fN = ReadFlag(FLAG_N, emitPtr, PPC_R10);
								fV = ReadFlag(FLAG_V, emitPtr, PPC_R12);
								*emitPtr++ = PPC_XOR(PPC_R11, fN, fV);
								branchIfZero = (cond == 0xA); // GE
							} else if (cond == 0xC || cond == 0xD) {
								// GT takes branch if Z | (N ^ V) == 0. LE takes branch if Z | (N ^ V) != 0.
								fN = ReadFlag(FLAG_N, emitPtr, PPC_R10);
								fV = ReadFlag(FLAG_V, emitPtr, PPC_R12);
								*emitPtr++ = PPC_XOR(PPC_R11, fN, fV);
								// fN's register (R10) is no longer needed once consumed by the XOR
								// above, so it's safe to reuse it here for fZ.
								fZ = ReadFlag(FLAG_Z, emitPtr, PPC_R10);
								*emitPtr++ = PPC_OR(PPC_R11, PPC_R11, fZ);
								branchIfZero = (cond == 0xC); // GT
							}
							*emitPtr++ = PPC_CMPWI(0, PPC_R11, 0);
							branchSkipTruePath = emitPtr;
							if (branchIfZero) *emitPtr++ = PPC_BNE(0);
							else              *emitPtr++ = PPC_BEQ(0);
						}

						// TRUE PATH (Branch Taken Exit)
						// Fetch paid statically (S_current) + target S + target N + 3 internal cycles
						u32 takenPenalty = STATIC_CODE_TICKS_SEQ16(currentPC + 2) +
										   STATIC_CODE_TICKS_SEQ16(targetPC) +
										   STATIC_CODE_TICKS_16(targetPC) + 3;

						blockCostEstimate += takenPenalty;
						EmitPrefetchSync(emitPtr, chunkInstrCount + 1, chunkStaticCycles + takenPenalty, chunkStartPC);
						*emitPtr++ = PPC_LI(PPC_R5, 0); // Branch taken flushes prefetch buffer

						// Emit the dirty flags and registers WITHOUT clearing the compiler's tracking state
						EmitDirtyFlagFlush(emitPtr);
						EmitDirtyRegisterFlush(emitPtr);

						// Synchronize outResult metadata before exiting block
						EmitResultMetadata(emitPtr, instrCount + 1, 0);

						// Synchronize Pipeline PC
						*emitPtr++ = PPC_LIS(PPC_R29, (targetPC + 4) >> 16);
						*emitPtr++ = PPC_ORI(PPC_R29, PPC_R29, (targetPC + 4) & 0xFFFF);

						*emitPtr++ = PPC_LIS(PPC_R4, targetPC >> 16);
						*emitPtr++ = PPC_ORI(PPC_R4, PPC_R4, targetPC & 0xFFFF);
						s32 takenStubOffset = (s32)((u8*)cache.linkerStubAddress - (u8*)emitPtr);
						*emitPtr++ = PPC_BL(takenStubOffset);

						// Prevent fall-through into block remainder
						s32 branchReturnOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
						*emitPtr++ = PPC_B(branchReturnOffset);

						// Back-patch the guard branch to skip exactly the stub we just emitted
						u32* truePathEnd = emitPtr;
						u32 skipOffset = (u32)((truePathEnd - branchSkipTruePath) * 4);

						bool guardBranchIsBEQ = branchIfSet;
						if (isComposite) guardBranchIsBEQ = !branchIfZero;

						if (guardBranchIsBEQ) {
							*branchSkipTruePath = PPC_BEQ(skipOffset);
						} else {
							*branchSkipTruePath = PPC_BNE(skipOffset);
						}

						// FALSE PATH (Branch Not Taken)
						AddCost(STATIC_CODE_TICKS_SEQ16(currentPC + 2) + 1);
					} else {
						JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_CONDITIONAL_BRANCH);
						endBlock = true;
						break;
					}
				}
				else {
					endBlock = true;
					JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_SWI_OPCODE); // SWI Unsupported
				}
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Format 18: Unconditional Branch (B)
			// Covers: 0xE000 - 0xEFFF
			// -----------------------------------------------------------------
			case 28: {
				EnsureArenaAllocated();

				// 1. Calculate Target PC
				// Extract 11-bit offset, shift left 21 bits to align sign bit,
				// then arithmetic shift right 20 bits (sign extends and multiplies by 2).
				s32 sOffset = (s32)((opcode & 0x07FF) << 21);
				sOffset >>= 20;
				u32 targetPC = currentPC + 4 + sOffset;

				// 2. Calculate Pipeline Penalty
				// Unconditional branch breaks prefetch and forces a full N+S cycle refill from the Target
				u32 takenPenalty = STATIC_CODE_TICKS_SEQ16(targetPC) * 2 + STATIC_CODE_TICKS_16(targetPC) + 3;

				blockCostEstimate += takenPenalty;
				EmitPrefetchSync(emitPtr, chunkInstrCount + 1, chunkStaticCycles + takenPenalty, chunkStartPC);
				*emitPtr++ = PPC_LI(PPC_R5, 0); // Branch taken flushes prefetch buffer

				// 3. JIT EXIT: Flush State
				FlushDirtyFlags(emitPtr);
				FlushDirtyRegisters(emitPtr);

				// Synchronize outResult metadata before exiting block
				EmitResultMetadata(emitPtr, instrCount + 1, 0);

				// 4. Synchronize Pipeline PC & Linker Stub Address
				*emitPtr++ = PPC_LIS(PPC_R29, (targetPC + 4) >> 16);
				*emitPtr++ = PPC_ORI(PPC_R29, PPC_R29, (targetPC + 4) & 0xFFFF);

				*emitPtr++ = PPC_LIS(PPC_R4, targetPC >> 16);
				*emitPtr++ = PPC_ORI(PPC_R4, PPC_R4, targetPC & 0xFFFF);
				s32 takenStubOffset = (s32)((u8*)cache.linkerStubAddress - (u8*)emitPtr);
				*emitPtr++ = PPC_BL(takenStubOffset);

				// Prevent fall-through into block remainder
				s32 branchReturnOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
				*emitPtr++ = PPC_B(branchReturnOffset);

				// Unconditional branch ends the block naturally
				endBlock = true;
				blockTerminatedEarly = true;
				break;
			}
			// -----------------------------------------------------------------
			// THUMB Formats 18 & 19: Branch with Link (BL)
			// Covers: 0xF000 - 0xFFFF
			// -----------------------------------------------------------------
			case 30: {
				// Prevent the 4-byte BL instruction from spanning a page boundary
				if ((currentPC >> 10) != ((currentPC + 2) >> 10)) {
					endBlock = true;
					break;
				}
				u16 nextOpcode = CPUReadHalfWord(currentPC + 2);
				if ((nextOpcode & 0xF800) == 0xF800) {
					EnsureArenaAllocated();

					u32 offsetHigh = opcode & 0x07FF;
					u32 offsetLow = nextOpcode & 0x07FF;

					// Cast to signed BEFORE right shifting to force an arithmetic shift (sign extension)
					s32 sOffset = (s32)(offsetHigh << 21);
					sOffset >>= 9;
					sOffset |= (offsetLow << 1);

					u32 targetPC = currentPC + 4 + sOffset;

					// 1. Update LR (GBA R14) with the return address: (currentPC + 4) | 1
					u32 returnPC = (currentPC + 4) | 1;
					u32 hostLr = WriteGBAReg(14, emitPtr, true, lockedMask); // Overwrite completely
					*emitPtr++ = PPC_LIS(hostLr, returnPC >> 16);
					*emitPtr++ = PPC_ORI(hostLr, hostLr, returnPC & 0xFFFF);

					// 2. JIT EXIT: Branch Taken
					// PIPELINE SYNC: BL evaluates prefix at currentPC+2, and suffix at targetPC using N-cycle
					u32 takenPenalty = STATIC_CODE_TICKS_SEQ16(currentPC + 2) + 1 +
									   (STATIC_CODE_TICKS_SEQ16(targetPC) * 2) + STATIC_CODE_TICKS_16(targetPC) + 3;

					blockCostEstimate += takenPenalty;
					EmitPrefetchSync(emitPtr, chunkInstrCount + 1, chunkStaticCycles + takenPenalty, chunkStartPC);
					*emitPtr++ = PPC_LI(PPC_R5, 0); // Branch taken flushes prefetch buffer
					
					// Flush dirty flags and registers before dynamic block exit
					FlushDirtyFlags(emitPtr);
					FlushDirtyRegisters(emitPtr);

					// Populate result metadata directly to memory
					EmitResultMetadata(emitPtr, instrCount + 2, 0);

					// Synchronize Pipeline PC
					*emitPtr++ = PPC_LIS(PPC_R29, (targetPC + 4) >> 16);
					*emitPtr++ = PPC_ORI(PPC_R29, PPC_R29, (targetPC + 4) & 0xFFFF);

					*emitPtr++ = PPC_LIS(PPC_R4, targetPC >> 16);
					*emitPtr++ = PPC_ORI(PPC_R4, PPC_R4, targetPC & 0xFFFF);
					s32 takenStubOffset = (s32)((u8*)cache.linkerStubAddress - (u8*)emitPtr);
					*emitPtr++ = PPC_BL(takenStubOffset);

					// Prevent fall-through into block remainder / deferred bailouts
					s32 branchReturnOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
					*emitPtr++ = PPC_B(branchReturnOffset);

					// BL is two THUMB halfwords (prefix + suffix), not one.
					instrCount += 2;
					currentPC += 4;
					endBlock = true;
					blockTerminatedEarly = true;
					break;
				} else {
					JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_BRANCH_WITH_LINK);
					endBlock = true;
				}
				break;
			}
			default: {
				JIT_LOG_BAILOUT(currentPC, opcode, BAILOUT_UNSUPPORTED_OPCODE);
				endBlock = true;
				break;
			}
		}
		if (!endBlock) {
			chunkInstrCount++;
			instrCount++;
			currentPC += 2;
		}
	}

	if (instrCount == 0) {
		JIT_LOG_ARENA(startPC, arenaOffsetStart, MAX_WORDS, 0, MAX_WORDS);
		// Nothing was ever compilable -- the arena was never touched at all.
		return cache.registerBlock(startPC, 0, nullptr);
	}

	// 1. Allocate space to jump over the bailouts for ANY fall-through path
	u32* branchSkipBailouts = nullptr;
	if (bailoutCount > 0 && !blockTerminatedEarly) {
		branchSkipBailouts = emitPtr++;
	}

	// =========================================================================
	// DEFERRED BAILOUT GENERATION
	// =========================================================================
	for (u32 i = 0; i < bailoutCount; i++) {
		u32* target = emitPtr;
		u32 offset = (u32)((target - bailouts[i].branchPtr) * 4);

		// 1. Back-patch the original inline branch offset
		switch (bailouts[i].cond) {
			case COND_BEQ: *bailouts[i].branchPtr = PPC_BEQ(offset); break;
			case COND_BNE: *bailouts[i].branchPtr = PPC_BNE(offset); break;
			case COND_BGE: *bailouts[i].branchPtr = PPC_BGE(offset); break;
			case COND_BLT: *bailouts[i].branchPtr = PPC_BLT(offset); break;
			case COND_BLE: *bailouts[i].branchPtr = PPC_BLE(offset); break;
		}

		// 2. Return to C++ Interpreter
		// Since registers were eagerly flushed prior to the guard, state is perfect.
		*emitPtr++ = PPC_ADDI(PPC_R3, PPC_R3, bailouts[i].cycles);

		// Populate result metadata directly to memory
		EmitResultMetadata(emitPtr, bailouts[i].instructions, 1);

		*emitPtr++ = PPC_LIS(PPC_R4, bailouts[i].pc >> 16);
		*emitPtr++ = PPC_ORI(PPC_R4, PPC_R4, bailouts[i].pc & 0xFFFF);
		s32 returnOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
		*emitPtr++ = PPC_B(returnOffset);
	}

	// 2. Back-patch the fall-through jump to land exactly at the Epilogue
	if (branchSkipBailouts) {
		*branchSkipBailouts = PPC_B((u32)((emitPtr - branchSkipBailouts) * 4));
	}

	if (!blockTerminatedEarly) {
		// Default Epilogue
		EmitPrefetchSync(emitPtr, chunkInstrCount, chunkStaticCycles, chunkStartPC);

		// 1. Synchronize all modified Lazy Flags and Registers back to memory
		FlushDirtyFlags(emitPtr);
		FlushDirtyRegisters(emitPtr);

		// Populate result metadata directly to memory
		EmitResultMetadata(emitPtr, instrCount, 0);

		// 2. Synchronize R29 (GBA R15) so the incoming chained block inherits the correct pipeline PC
		*emitPtr++ = PPC_LIS(PPC_R29, (currentPC + 4) >> 16);
		*emitPtr++ = PPC_ORI(PPC_R29, PPC_R29, (currentPC + 4) & 0xFFFF);

		*emitPtr++ = PPC_LIS(PPC_R4, currentPC >> 16);
		*emitPtr++ = PPC_ORI(PPC_R4, PPC_R4, currentPC & 0xFFFF);
		s32 defaultStubOffset = (s32)((u8*)cache.linkerStubAddress - (u8*)emitPtr);
		*emitPtr++ = PPC_BL(defaultStubOffset);

		// Prevent fall-through into SMC Bailouts
		s32 epilogueReturnOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
		*emitPtr++ = PPC_B(epilogueReturnOffset);
	}

	// =========================================================================
	// SMC BAILOUTS
	// =========================================================================
	for (u32 i = 0; i < smcBailoutCount; i++) {
		const SMCBailoutPatch& patch = smcBailoutList[i];

		 // Patch placeholder PPC_BNE branch to point HERE
		s32 branchOffset = (s32)(emitPtr - patch.branchLocation);
		*patch.branchLocation = PPC_BNE(branchOffset * 4);

		 // Add cycle penalty accumulated so far in the chunk
		if (patch.cycles > 0) {
			*emitPtr++ = PPC_ADDI(PPC_R3, PPC_R3, patch.cycles);
		}

		// State is already flushed by EmitEagerStateFlush() in the memory handlers.
		// Simply write the SMC metadata and branch back to C++
		EmitResultMetadata(emitPtr, patch.instructions, 1, 1); // count, bailedOut=1, smcHit=1

		// Set smcAddress
		*emitPtr++ = PPC_LWZ(PPC_R10, 1, 88);
		*emitPtr++ = PPC_STW(patch.eaReg, PPC_R10, 20);

		// Record resume PC (we bail BEFORE executing, so resume at current instruction)
		*emitPtr++ = PPC_LIS(PPC_R4, patch.pc >> 16);
		*emitPtr++ = PPC_ORI(PPC_R4, PPC_R4, patch.pc & 0xFFFF);
		
		// Jump directly to the C++ linker return address
		s32 returnOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
		*emitPtr++ = PPC_B(returnOffset);
	}

	// --- QUOTA SHIELD BAILOUT STUB ---
	u32* yieldTarget = emitPtr;

	// Synchronize metadata (0 instructions executed, bailedOut = 1)
	EmitResultMetadata(emitPtr, 0, 1);

	*emitPtr++ = PPC_LIS(PPC_R4, startPC >> 16);
	*emitPtr++ = PPC_ORI(PPC_R4, PPC_R4, startPC & 0xFFFF);
	s32 yieldOffset = (s32)((u8*)cache.linkerReturnAddress - (u8*)emitPtr);
	*emitPtr++ = PPC_B(yieldOffset);

	// Block only starts if the remaining event budget covers its estimated worst case:
	// yield when (R3 >= -bound). +25% +16 absorbs costs the static estimate can't see
	// (multi-register transfers, data wait states, MUL early-out).
	u32 shieldBound = blockCostEstimate + (blockCostEstimate >> 2) + 16;
	if (shieldBound > JIT_EVENT_TOLERANCE) shieldBound -= JIT_EVENT_TOLERANCE;
	else shieldBound = 0;
	if (shieldBound > 30000) shieldBound = 30000;
	*quotaCmp = PPC_CMPWI(0, PPC_R3, -(s32)shieldBound);

	// Patch the prologue guard to hit this yield stub
	*quotaGuard = PPC_BGE((u32)((yieldTarget - quotaGuard) * 4));

	u32 emittedWords = (u32)(emitPtr - blockStart);
	u32 actualBytes = emittedWords * sizeof(u32);
	u32 allocatedBytes = MAX_WORDS * sizeof(u32);
	
	// Round UP actualBytes to the nearest 32-byte cache line
	u32 committedBytes = (actualBytes + 31) & ~31;
	
	// Branchless 32-byte aligned rewind (protects against unsigned underflow natively)
	s32 diff = (s32)(allocatedBytes - committedBytes);
	u32 rewindAmount = diff & ~(diff >> 31);

	JIT_LOG_ARENA(startPC, arenaOffsetStart, MAX_WORDS, emittedWords, rewindAmount / sizeof(u32));

	cache.rewindJITMemory(rewindAmount);
	JIT_CODE_MARK_DIRTY(blockStart, actualBytes);

	return cache.registerBlock(startPC, instrCount, (JITBlockFunc)blockStart);
}

#endif // VBA_JIT
