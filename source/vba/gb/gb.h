#ifndef GB_H
#define GB_H

#include "../common/Port.h"

#define C_FLAG 0x10
#define H_FLAG 0x20
#define N_FLAG 0x40
#define Z_FLAG 0x80

// B0 is the least significant byte of W (low byte of the pair, eg. F of AF)
typedef union {
  struct {
#ifdef VBA_BIG_ENDIAN
    u8 B1, B0;
#else
    u8 B0, B1;
#endif
  } B;
  u16 W;
} gbRegister;

extern gbRegister AF, BC, DE, HL, SP, PC;
extern u16 IFF;
int gbDis(char *, u16);

bool gbUpdateSizes();
void gbEmulate(int);
void gbWriteMemory(u16, u8);
void gbDrawLine();
void gbGetHardwareType();
void gbReset();
void gbCleanUp();
bool gbWriteMemSaveState(char *, int);
bool gbReadMemSaveState(char *, int);
void gbSgbRenderBorder();

extern int gbHardware;

extern struct EmulatedSystem GBSystem;

// For VBA-GX
bool MemgbReadBatteryFile(char * membuffer, int read);
int MemgbWriteBatteryFile(char * membuffer);

#endif // GB_H
