# SPDX-FileCopyrightText: 2003 Argonne National Laboratory
#
# SPDX-License-Identifier: EPICS

TOP=../..

include $(TOP)/configure/CONFIG
#----------------------------------------
#  ADD MACRO DEFINITIONS AFTER THIS LINE
#=============================

#=============================
# Build the IOC application

PROD_IOC = sample
# sample.dbd will be created and installed
DBD += sample.dbd

# sample.dbd will be made up from these files:
sample_DBD += base.dbd
sample_DBD += axiMmio.dbd

# Include dbd files from all support applications:
#sample_DBD += xxx.dbd

# Add all the support libraries needed by this IOC
#sample_LIBS += xxx

# sample_registerRecordDeviceDriver.cpp derives from sample.dbd
sample_SRCS += sample_registerRecordDeviceDriver.cpp

# Build the main IOC entry point on workstation OSs.
sample_SRCS_DEFAULT += sampleMain.cpp
sample_SRCS_vxWorks += -nil-

# Add support from base/src/vxWorks if needed
#sample_OBJS_vxWorks += $(EPICS_BASE_BIN)/vxComLibrary

sample_LIBS += axiMmio

# Finally link to the EPICS Base libraries
sample_LIBS += $(EPICS_BASE_IOC_LIBS)

#===========================

include $(TOP)/configure/RULES
#----------------------------------------
#  ADD RULES AFTER THIS LINE

