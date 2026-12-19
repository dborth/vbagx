#include <string.h>

#include "Util.h"
#include "common/Port.h"

extern "C" {
#include "common/memgzio.h"
}

static int (ZEXPORT *utilGzWriteFunc)(gzFile, const voidp, unsigned int) = NULL;
static int (ZEXPORT *utilGzReadFunc)(gzFile, voidp, unsigned int) = NULL;
static int (ZEXPORT *utilGzCloseFunc)(gzFile) = NULL;
static z_off_t (ZEXPORT *utilGzSeekFunc)(gzFile, z_off_t, int) = NULL;

extern bool cpuIsMultiBoot;

bool utilIsGBAImage(const char * file)
{
  cpuIsMultiBoot = false;
  if(strlen(file) > 4) {
    const char * p = strrchr(file,'.');

    if(p != NULL) {
      if((strcasecmp(p, ".agb") == 0) ||
         (strcasecmp(p, ".gba") == 0) ||
         (strcasecmp(p, ".bin") == 0) ||
         (strcasecmp(p, ".elf") == 0))
        return true;
      if(strcasecmp(p, ".mb") == 0) {
        cpuIsMultiBoot = true;
        return true;
      }
    }
  }

  return false;
}

bool utilIsGBImage(const char * file)
{
  if(strlen(file) > 4) {
    const char * p = strrchr(file,'.');

    if(p != NULL) {
      if((strcasecmp(p, ".dmg") == 0) ||
         (strcasecmp(p, ".gb") == 0) ||
         (strcasecmp(p, ".gbc") == 0) ||
         (strcasecmp(p, ".cgb") == 0) ||
         (strcasecmp(p, ".sgb") == 0))
        return true;
    }
  }

  return false;
}

void utilWriteInt(gzFile gzFile, int i)
{
  utilGzWriteBE(gzFile, &i, sizeof(int), sizeof(int));
}

int utilReadInt(gzFile gzFile)
{
  int i = 0;
  utilGzReadBE(gzFile, &i, sizeof(int), sizeof(int));
  return i;
}

void utilReadData(gzFile gzFile, variable_desc* data)
{
  while(data->address) {
    utilGzReadBE(gzFile, data->address, data->size, data->width);
    data++;
  }
}

void utilReadDataSkip(gzFile gzFile, variable_desc* data)
{
  while(data->address) {
    utilGzSeek(gzFile, data->size, SEEK_CUR);
    data++;
  }
}

void utilWriteData(gzFile gzFile, variable_desc *data)
{
  while(data->address) {
    utilGzWriteBE(gzFile, data->address, data->size, data->width);
    data++;
  }
}

gzFile utilMemGzOpen(char *memory, int available, const char *mode)
{
  utilGzWriteFunc = memgzwrite;
  utilGzReadFunc = memgzread;
  utilGzCloseFunc = memgzclose;
  utilGzSeekFunc = memgzseek;

  return memgzopen(memory, available, mode);
}

// Reverses the bytes of each width sized element: a no-op on big-endian targets
static void utilSwapElements(void *data, unsigned int len, int width)
{
#ifdef VBA_LITTLE_ENDIAN
  unsigned char *p = (unsigned char *)data;
  unsigned char t;
  if(width == 2) {
    for(unsigned int i = 0; i + 1 < len; i += 2) {
      t = p[i]; p[i] = p[i+1]; p[i+1] = t;
    }
  } else if(width == 4) {
    for(unsigned int i = 0; i + 3 < len; i += 4) {
      t = p[i]; p[i] = p[i+3]; p[i+3] = t;
      t = p[i+1]; p[i+1] = p[i+2]; p[i+2] = t;
    }
  } else if(width == 8) {
    for(unsigned int i = 0; i + 7 < len; i += 8) {
      for(int j = 0; j < 4; j++) {
        t = p[i+j]; p[i+j] = p[i+7-j]; p[i+7-j] = t;
      }
    }
  }
#else
  (void)data; (void)len; (void)width;
#endif
}

int utilGzWrite(gzFile file, const voidp buffer, unsigned int len)
{
  return utilGzWriteFunc(file, buffer, len);
}

int utilGzRead(gzFile file, voidp buffer, unsigned int len)
{
  return utilGzReadFunc(file, buffer, len);
}

int utilGzWriteBE(gzFile file, const voidp buffer, unsigned int len, int width)
{
#ifdef VBA_LITTLE_ENDIAN
  if(width > 1) {
    const unsigned char *src = (const unsigned char *)buffer;
    unsigned char tmp[512]; // multiple of 8
    int total = 0;
    while(len) {
      unsigned int n = len > sizeof(tmp) ? sizeof(tmp) : len;
      memcpy(tmp, src, n);
      utilSwapElements(tmp, n, width);
      total += utilGzWrite(file, tmp, n);
      src += n;
      len -= n;
    }
    return total;
  }
#else
  (void)width;
#endif
  return utilGzWrite(file, buffer, len);
}

int utilGzReadBE(gzFile file, voidp buffer, unsigned int len, int width)
{
  int res = utilGzRead(file, buffer, len);
  if(res > 0 && width > 1)
    utilSwapElements(buffer, (unsigned int)res - ((unsigned int)res % width), width);
  return res;
}

int utilGzClose(gzFile file)
{
  return utilGzCloseFunc(file);
}

z_off_t utilGzSeek(gzFile file, z_off_t offset, int whence)
{
	return utilGzSeekFunc(file, offset, whence);
}

long utilGzMemTell(gzFile file)
{
  return memtell(file);
}
