#ifndef UTIL_H
#define UTIL_H

#include <type_traits>
#include "System.h"

enum IMAGE_TYPE {
  IMAGE_UNKNOWN = -1,
  IMAGE_GBA     = 0,
  IMAGE_GB      = 1
};

// save game
//
// Multi-byte values in a state are always stored big-endian, which is what the
// PowerPC consoles write natively, so that states can be moved between
// platforms. On little-endian targets they are byte swapped when written and
// read, so a variable_desc has to say what the elements of the variable are.
//
// Use UTIL_VAR (a variable, with the type that is stored), UTIL_BYTES (plain
// bytes at a runtime address), UTIL_SKIP (data that is read and ignored) and
// terminate a table with UTIL_END.
struct variable_desc {
	void *address;
	int size;  // total size in bytes
	int width; // size of each element in bytes: 1 (not swapped), 2, 4 or 8
	constexpr variable_desc(void *a, int s, int w) : address(a), size(s), width(w) {}
};

template <typename T>
constexpr int utilElementWidth()
{
	return sizeof(typename std::remove_all_extents<T>::type);
}

template <typename T, typename V>
constexpr variable_desc utilVar(V &var)
{
	static_assert(sizeof(T) == sizeof(V), "variable_desc size differs from the size of the variable");
	static_assert(utilElementWidth<T>() == 1 || utilElementWidth<T>() == 2 || utilElementWidth<T>() == 4 ||
		utilElementWidth<T>() == 8, "variable_desc elements must be 1, 2, 4 or 8 bytes");
	return variable_desc(&var, (int)sizeof(T), utilElementWidth<T>());
}

#define UTIL_VAR(var, type) utilVar<type>(var)
#define UTIL_BYTES(ptr, size) variable_desc((ptr), (size), 1)
#define UTIL_SKIP(buffer, type) variable_desc((buffer), (int)sizeof(type), utilElementWidth<type>())
#define UTIL_END variable_desc(NULL, 0, 0)

bool utilIsGBAImage(const char *);
bool utilIsGBImage(const char *);

void utilWriteData(gzFile, variable_desc *);
void utilReadData(gzFile, variable_desc *);
void utilReadDataSkip(gzFile, variable_desc *);
int utilReadInt(gzFile);
void utilWriteInt(gzFile, int);
gzFile utilMemGzOpen(char *memory, int available, const char *mode);
int utilGzWrite(gzFile file, const voidp buffer, unsigned int len);
int utilGzRead(gzFile file, voidp buffer, unsigned int len);
// Same, for data made of 2 or 4 byte elements that are stored big-endian
int utilGzWriteBE(gzFile file, const voidp buffer, unsigned int len, int width);
int utilGzReadBE(gzFile file, voidp buffer, unsigned int len, int width);
int utilGzClose(gzFile file);
z_off_t utilGzSeek(gzFile file, z_off_t offset, int whence);
long utilGzMemTell(gzFile file);

#endif // UTIL_H
