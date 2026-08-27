#include <linux/module.h>
#define INCLUDE_VERMAGIC
#include <linux/build-salt.h>
#include <linux/elfnote-lto.h>
#include <linux/export-internal.h>
#include <linux/vermagic.h>
#include <linux/compiler.h>

#ifdef CONFIG_UNWINDER_ORC
#include <asm/orc_header.h>
ORC_HEADER;
#endif

BUILD_SALT;
BUILD_LTO_INFO;

MODULE_INFO(vermagic, VERMAGIC_STRING);
MODULE_INFO(name, KBUILD_MODNAME);

__visible struct module __this_module
__section(".gnu.linkonce.this_module") = {
	.name = KBUILD_MODNAME,
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};

#ifdef CONFIG_MITIGATION_RETPOLINE
MODULE_INFO(retpoline, "Y");
#endif



static const struct modversion_info ____versions[]
__used __section("__versions") = {
	{ 0x88db9f48, "__check_object_size" },
	{ 0x13c49cc2, "_copy_from_user" },
	{ 0x122c3a7e, "_printk" },
	{ 0x6b10bee1, "_copy_to_user" },
	{ 0xe2c17b5d, "__SCT__might_resched" },
	{ 0xfe487975, "init_wait_entry" },
	{ 0x1000e51, "schedule" },
	{ 0x8c26d495, "prepare_to_wait_event" },
	{ 0x92540fbf, "finish_wait" },
	{ 0xa9e69def, "gpiod_set_value_cansleep" },
	{ 0xf0fdf6cb, "__stack_chk_fail" },
	{ 0x3cfc3eba, "platform_driver_unregister" },
	{ 0x3c12dfe, "cancel_work_sync" },
	{ 0xad70ba05, "device_destroy" },
	{ 0x2527e089, "class_destroy" },
	{ 0x2d3fd0fb, "cdev_del" },
	{ 0x6091b333, "unregister_chrdev_region" },
	{ 0x37a0cba, "kfree" },
	{ 0x69acdf38, "memcpy" },
	{ 0xe2964344, "__wake_up" },
	{ 0x54b1fac6, "__ubsan_handle_load_invalid_value" },
	{ 0x4c03a563, "random_kmalloc_seed" },
	{ 0xf5c9f2db, "kmalloc_caches" },
	{ 0x94cba22d, "kmalloc_trace" },
	{ 0x9ed12e20, "kmalloc_large" },
	{ 0xcefb0c9f, "__mutex_init" },
	{ 0xd9a5ea54, "__init_waitqueue_head" },
	{ 0xe3ec2f2b, "alloc_chrdev_region" },
	{ 0x3338fbe5, "cdev_init" },
	{ 0x34808065, "cdev_add" },
	{ 0x79a7c8eb, "class_create" },
	{ 0x1d96a8fa, "device_create" },
	{ 0x8f7114d6, "__platform_driver_register" },
	{ 0x2d3385d3, "system_wq" },
	{ 0xc5b6f236, "queue_work_on" },
	{ 0x482b4307, "default_llseek" },
	{ 0xbdfb6dbb, "__fentry__" },
	{ 0x5b8239ca, "__x86_return_thunk" },
	{ 0x65487097, "__x86_indirect_thunk_rax" },
	{ 0x4dfa8d4b, "mutex_lock" },
	{ 0x3213f038, "mutex_unlock" },
	{ 0xc11d0110, "devm_gpiod_get" },
	{ 0xefb58e60, "gpiod_to_irq" },
	{ 0xbfccb243, "devm_request_threaded_irq" },
	{ 0xb165f690, "_dev_info" },
	{ 0x7671ec45, "_dev_err" },
	{ 0x2f93810, "module_layout" },
};

MODULE_INFO(depends, "");

MODULE_ALIAS("of:N*T*Ccustom,data-acquisition");
MODULE_ALIAS("of:N*T*Ccustom,data-acquisitionC*");

MODULE_INFO(srcversion, "CFD679BDFD27C736ACFFD1C");
