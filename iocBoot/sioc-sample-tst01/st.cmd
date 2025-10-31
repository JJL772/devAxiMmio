#!../../bin/linux-aarch64/sample

< envPaths

# Register all support components
dbLoadDatabase "../../dbd/sample.dbd"
sample_registerRecordDeviceDriver(pdbbase) 

# add an axi mmio region
axiMmioAdd("axi0", "/dev/axi_memory_map", "0x400000000", "0x10000")

# Load record instances
dbLoadRecords("../../db/AxiVersion.db","P=SYS:,REG=axi0,B=0x0")
dbLoadRecords("../../db/AxiVersionSocCore.db","P=SYS:,REG=axi0,B=0x0")

iocInit()

