
#define USE_TYPED_DSET

#include <iocsh.h>
#include <aiRecord.h>
#include <longinRecord.h>
#include <epicsExport.h>
#include <int64inRecord.h>
#include <longoutRecord.h>
#include <string.h>
#include <stdlib.h>
#include <recGbl.h>
#include <alarm.h>
#include <epicsStdlib.h>
#include <type_traits>
#include <vector>

#include "DmaDriver.h"

struct axi_mmio_region
{
  std::string name;
  std::string device;
  void* ptr;
  int fd;
  size_t size;
  size_t offset;
};

std::vector<axi_mmio_region> regions;

struct axi_mmio_dpvt
{
  uint32_t offset = 0; /* offset within mmio region */
  uint32_t bits = 0;   /* # of bits (max of 32 for AXI) */
  uint32_t bitOff = 0; /* bit offset */
  uint32_t base = 0;   /* base address. offset is computed from this */

  uint64_t mask = 0;
  struct axi_mmio_region* reg = nullptr;
};

template<typename T>
long axi_init_record(struct dbCommon* rec);

/**********************************************************************************
 * Common utility code
\**********************************************************************************/

template<typename T>
T rdReg(struct axi_mmio_dpvt* dpvt, long* ret)
{
  *ret = 0;

  if (dpvt->reg->ptr) { /* proper mmio */
    uint8_t* pt = ((uint8_t*)dpvt->reg->ptr) + dpvt->offset + dpvt->base;
    return *(T*)pt;
  }
  else { /* ioctl interface */
    if (std::is_same_v<T, uint64_t>) {
      uint32_t lo, hi;
      if (dmaReadRegister(dpvt->reg->fd, dpvt->reg->offset + dpvt->base + dpvt->offset, &lo) < 0)
        *ret = -1;
      if (dmaReadRegister(dpvt->reg->fd, dpvt->reg->offset + dpvt->base + dpvt->offset + 4, &hi) < 0)
        *ret = -1;
      return (uint64_t(hi) << 32) | lo;
    }
    else {
      uint32_t out;
      if (dmaReadRegister(dpvt->reg->fd, dpvt->reg->offset + dpvt->base + dpvt->offset, &out) < 0)
        *ret= -1;
      return out;
    }
  }
}

template<typename T>
long wrReg(struct axi_mmio_dpvt* dpvt, T v)
{
  if (dpvt->reg->ptr) { /* proper mmio */
    *(T*)((uint8_t*)dpvt->reg->ptr + dpvt->offset + dpvt->base) = v;
  }
  else { /* ioctl */
    if (std::is_same_v<T, uint64_t>) {
      uint32_t lo = v & 0xFFFFFFFF;
      uint32_t hi = (v >> 32) & 0xFFFFFFFF;
      if (dmaWriteRegister(dpvt->reg->fd, dpvt->reg->offset + dpvt->base + dpvt->offset, lo) < 0)
        return -1;
      if (dmaWriteRegister(dpvt->reg->fd, dpvt->reg->offset + dpvt->base + dpvt->offset + 4, hi) < 0)
        return -1;
    }
    else {
      if (dmaWriteRegister(dpvt->reg->fd, dpvt->reg->offset + dpvt->base + dpvt->offset, v) < 0)
        return -1;
    }
  }
  return 0;
}

template<typename T>
static bool
parseUInt(const char* buf, T& ui)
{
  int base = 10;
  if (*buf == '0' && (buf[1] == 'x' || buf[1] == 'X')) {
    base = 16;
    buf += 2;
  }

  if constexpr (std::is_same_v<T, epicsUInt64>)
    return 0 == epicsParseUInt64(buf, &ui, base, nullptr);
  else if (std::is_same_v<T, epicsUInt32>)
    return 0 == epicsParseUInt32(buf, &ui, base, nullptr);
  else
    assert(0);
  return false;
}

template<typename T>
long
axi_init_record(struct dbCommon* rec)
{
  T* prec = (T*)rec;
  /* input link in the format REGION,OFFSET,TYPE */
  char buf[256];
  if constexpr (std::is_same_v<T, longinRecord> || std::is_same_v<T, int64inRecord> || std::is_same_v<T, aiRecord>)
    strncpy(buf, prec->inp.value.instio.string, sizeof(buf));
  else
    strncpy(buf, prec->out.value.instio.string, sizeof(buf));
  buf[sizeof(buf)-1] = 0;
  
  std::string rname;
  epicsUInt32 offset = 0;
  epicsUInt32 bits = 0;
  epicsUInt32 bitOff = 0;
  epicsUInt32 base = 0;

  /* parse the params passed in by INST_IO string */
  for (char* param = strtok(buf, ","); param; param = strtok(nullptr, ",")) {
    if (!strncmp("reg=", param, 4)) {
      param += 4;
      rname = param;
      continue;
    }

    epicsUInt32 *pparam = nullptr;
    if (!strncmp("off=", param, 4))
      pparam = &offset, param += 4;
    else if (!strncmp("base=", param, 5))
      pparam = &base, param += 5;
    else if (!strncmp("bitOff=", param, 7))
      pparam = &bitOff, param += 7;
    else if (!strncmp("bits=", param, 5))
      pparam = &bits, param += 5;
    
    if (!pparam) {
      printf("Unknown parameter %s\n", buf);
      return S_dev_badCard;
    }
    
    if (!parseUInt<epicsUInt32>(param, *pparam)) {
      printf("Failed to parse INST_IO string %s\n", param);
      return S_dev_badCard;
    }
  }

  /* enforce 32-bit alignment for AXI registers */
  if ((offset % 4) != 0) {
    printf("Register offset 0x%X is not aligned to 4-byte boundary\n", offset);
    return S_dev_badCard;
  }

  /* can't be larger than a whole register or 0 */
  if (bits > 32 || !bits) {
    printf("Register with %d bits is out of range. 0 < X <= 32\n", bits);
    return S_dev_badCard;
  }

  /* same with the bit offset */
  if (bitOff > 31) {
    printf("Register with bit offset %d is out of range. 0 <= X < 32\n", bitOff);
    return S_dev_badCard;
  }
  
  /* find the region we belong to */
  axi_mmio_region* reg = nullptr;
  for (auto& r : regions) {
    if (r.name == rname) {
      reg = &r;
      break;
    }
  }

  if (!reg) {
    printf("Could not find mmio region '%s'\n", rname.c_str());
    return S_dev_badCard;
  }

  /* sanity check for size */
  if ((offset-bits/8) > reg->size) {
    printf("Offset 0x%X with %d bits out of range for region '%s' of size 0x%lX\n", offset, bits, reg->name.c_str(), reg->size);
    return S_dev_badInpType;
  }

  axi_mmio_dpvt* dpvt = new axi_mmio_dpvt;
  dpvt->offset = offset;
  dpvt->reg = reg;
  dpvt->bitOff = bitOff;
  dpvt->bits = bits;
  dpvt->base = base;
  dpvt->mask = (1ULL<<bits)-1;

  prec->dpvt = dpvt;
  return 0;
}

/**********************************************************************************
 * devAxiMmioLi
\**********************************************************************************/

long axi_li_read(struct longinRecord* rec);

longindset devAxiMmioLi = {
  .common = {
    .number = 5,
    .init_record = axi_init_record<longinRecord>,
  },
  .read_longin = axi_li_read,
};

epicsExportAddress(dset, devAxiMmioLi);

long
axi_li_read(longinRecord* rec)
{
  auto* dpvt = (axi_mmio_dpvt*)rec->dpvt;
  if (!dpvt) return -1;
  
  long ret;
  auto reg = rdReg<uint32_t>(dpvt, &ret);
  if (ret) {
    recGblSetSevr(rec, epicsAlarmComm, epicsSevMajor);
    return ret;
  }
  rec->val = (reg >> dpvt->bitOff) & dpvt->mask;
  return ret;
}

/**********************************************************************************
 * devAxiMmioInt64In
\**********************************************************************************/

long axi_i64in_read(struct int64inRecord* rec);

int64indset devAxiMmioInt64In = {
  .common = {
    .number = 5,
    .init_record = axi_init_record<int64inRecord>,
  },
  .read_int64in = axi_i64in_read,
};

epicsExportAddress(dset, devAxiMmioInt64In);

long
axi_i64in_read(int64inRecord* rec)
{
  auto* dpvt = (axi_mmio_dpvt*)rec->dpvt;
  if (!dpvt) return -1;

  long ret = 0;
  auto reg = rdReg<uint64_t>(dpvt, &ret);
  if (ret) {
    recGblSetSevr(rec, epicsAlarmComm, epicsSevMajor);
    return ret;
  }
  rec->val = (reg >> dpvt->bitOff) & dpvt->mask;
  return ret;
}

/**********************************************************************************
 * devAxiMmioLo
\**********************************************************************************/

long axi_lo_write(struct longoutRecord* rec);

longoutdset devAxiMmioLo = {
  .common = {
    .number = 5,
    .init_record = axi_init_record<longinRecord>,
  },
  .write_longout = axi_lo_write,
};

epicsExportAddress(dset, devAxiMmioLo);

long
axi_lo_write(longoutRecord* rec)
{
  auto* dpvt = (axi_mmio_dpvt*)rec->dpvt;
  if (!dpvt) return -1;

  if (wrReg<uint32_t>(dpvt, rec->val) < 0) {
    recGblSetSevr(rec, epicsAlarmComm, epicsSevMajor);
    return -1;
  }
  return 0;
}

/**********************************************************************************
 * iocsh funcs
\**********************************************************************************/

template<bool MMAP>
static void
axiMmioAddCallFunc(const iocshArgBuf* args)
{
  const char* name = args[0].sval;
  const char* dev = args[1].sval;
  const char* soff = args[2].sval;
  const char* ssize = args[3].sval;

  if (!name || !dev || !soff || !ssize) {
    printf("Invalid parameter\n");
    return ;
  }

  epicsUInt64 offset;
  epicsUInt32 size;

  if (!parseUInt<epicsUInt64>(soff, offset)) {
    printf("Invalid offset '%s'\n", soff);
    return;
  }

  if (!parseUInt<epicsUInt32>(ssize, size)) {
    printf("Invalid offset '%s'\n", ssize);
    return;
  }

  for (auto& reg : regions) {
    if (reg.name == name) {
      printf("Memory region %s already exists!\n", name);
      return;
    }
  }
  
  /* finally, attempt to open the device */
  int fd;
  if ((fd = open(dev, O_RDWR)) < 0) {
    perror("open");
    return;
  }
  
  /* attempt to map registers, if we're not using the ioctl interface */
  void* p = nullptr;
  if constexpr (MMAP) {
    if (!(p = dmaMapRegister(fd, offset, size))) {
      perror("dmaMapRegister");
      close(fd);
      return;
    }
  }

  axi_mmio_region nr;
  nr.name = strdup(name);
  nr.offset = offset;
  nr.size = size;
  nr.fd = fd;
  nr.ptr = p;
  nr.device = dev;

  /* splice it in */
  regions.push_back(nr);

  printf("added region %s at offset 0x%llX, size 0x%X\n", name, offset, size);
}

static void
axiMmioList(const iocshArgBuf* args)
{
  for (auto& reg : regions) {
    printf("%s:\n", reg.name.c_str());
    printf(" device=%s\n", reg.device.c_str());
    printf(" fd=%d\n", reg.fd);
    printf(" ptr=%p\n", reg.ptr);
    printf(" offset=0x%lX\n", reg.offset);
    printf(" size=0x%lX\n", reg.size);
  }
}

static void
axi_register_iocsh()
{
  {
    static const iocshArg a0 = {"name", iocshArgString};
    static const iocshArg a1 = {"device", iocshArgString};
    static const iocshArg a2 = {"offset", iocshArgString};
    static const iocshArg a3 = {"size", iocshArgString};
    static const iocshArg* args[] = {&a0, &a1, &a2, &a3};
    static iocshFuncDef func = {"axiMmioAdd", 4, args};
  #ifdef __aarch64__ /* use ioctl interface for arm */
    iocshRegister(&func, axiMmioAddCallFunc<false>);
  #else
    iocshRegister(&func, axiMmioAddCallFunc<true>);
  #endif
  }
  
  {
    static iocshFuncDef func = {"axiMmioList", 0, NULL};
    iocshRegister(&func, axiMmioList);
  }
}

epicsExportRegistrar(axi_register_iocsh);
