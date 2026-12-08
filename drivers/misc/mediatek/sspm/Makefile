# SPDX-License-Identifier: GPL-2.0
ccflags-y += -I$(srctree)/drivers/misc/mediatek/sspm
ccflags-y += -I$(srctree)/drivers/misc/mediatek/sspm/mt6873
obj-$(CONFIG_MTK_SSPM) += sspm_plt.o sspm_helper.o sspm_irq.o \
			  sspm_sysfs.o sspm_reservedmem.o sspm_logger_impl.o \
			  mt6873/sspm_ipi_timeout_cb.o sspm_emi_stub.o
