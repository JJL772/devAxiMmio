
#include <stdio.h>
#include <getopt.h>
#include <stdint.h>
#include <string>
#include <fcntl.h>

#include <epicsStdlib.h>

#include "DmaDriver.h"

static uint64_t
parseUInt(const char* str)
{
  int base = 10;
  if (*str == '0' && str[1] == 'x') {
    base = 16;
    str += 2;
  }
  
  epicsUInt64 u64 = UINT64_MAX;
  epicsParseUInt64(str, &u64, base, nullptr);
  return u64;
}

int
main(int argc,char *argv[])
{
  uint64_t size = 0, offset = 0;
  std::string dev;

  int opt;
  bool useioctl = false;
  while ((opt = getopt(argc, argv, "s:o:d:i")) != -1) {
    switch (opt) {
    case 's':
      size = parseUInt(optarg);
      break;
    case 'o':
      offset = parseUInt(optarg);
      break;
    case 'd':
      dev = optarg;
      break;
    case 'i':
      useioctl = true;
      break;
    default:
      exit(1);
    }
  }
  
  if (!size) {
    printf("Missing an argument (-s or -o)\n");
    exit(1);
  }
  
  int fd;
  if ((fd = open(dev.c_str(), O_RDWR)) < 0) {
    perror("open");
    exit(1);
  }

  void* p = nullptr;
  if (!useioctl) {
    if ((p = dmaMapRegister(fd, offset, size)) == nullptr) {
      perror("dmaMapRegister");
      exit(1);
    }
  }
  
  uint32_t* ptr = (uint32_t*)p;
  printf("0x%04X: ", 0);
  int ret;
  for (uint64_t i = 0; i < size; i += 4) {
    uint32_t dat;
    if (useioctl) {
      if ((ret = dmaReadRegister(fd, i + offset, &dat)) < 0) {
        printf("Fail\n");
        exit(1);
      }
    }
    else
      dat = ptr[i/4];
    printf("0x%08X ", dat);
    if (i == size-4) {
      puts(""); break;
    }
    if ((i / 4 + 1) % 8 == 0 && i) {
      printf("\n0x%04lX: ", i);
    }
  }

  if (!useioctl)
    dmaUnMapRegister(fd, p, size);
  close(fd);
}
