/* NIC-Agni on the WB5MMG: the program where ST's BLE_Ota starts it, as ST's BLE_HeartRate_ota
 * places it (STM32CubeWB v1.25.0): the vectors at 0x08007000, the first word of the update's tag
 * at 0x08007140, the last word at the image's end; RAM_SHARED for the two cores' mailboxes.
 * The flash: ST's loader 28 kB, the program 480 kB, the network's data 8 kB from 0x0807F000, then
 * the gateway's Z, the settings and the logs to 0x0808C000, where ST's stack begins. */

ENTRY(Reset_Handler)

_estack = 0x20030000;
_heap_size = 0x19000;   /* ST's Zigbee library allocates, 100 kB as ST's BLE_Zigbee examples */
_stack_size = 0x1000;

MEMORY
{
    FLASH (rx)       : ORIGIN = 0x08007000, LENGTH = 480K
    RAM1 (xrw)       : ORIGIN = 0x20000008, LENGTH = 0x2FFF8
    RAM_SHARED (xrw) : ORIGIN = 0x20030000, LENGTH = 10K
}

SECTIONS
{
    .isr_vector : { . = ALIGN(4); KEEP(*(.isr_vector)) . = ALIGN(4); } >FLASH
    .ota_region 0x08007140 : { KEEP(*(TAG_OTA_START)) . = ALIGN(4); } >FLASH
    .text :
    {
        . = ALIGN(4);
        *(.text) *(.text*) *(.glue_7) *(.glue_7t) *(.eh_frame)
        KEEP(*(.init)) KEEP(*(.fini))
        . = ALIGN(4);
    } >FLASH
    .rodata : { . = ALIGN(4); *(.rodata) *(.rodata*) . = ALIGN(4); } >FLASH
    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH
    .ARM : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } >FLASH
    .preinit_array :
    {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } >FLASH
    .init_array :
    {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } >FLASH
    .fini_array :
    {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } >FLASH

    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data) *(.data*) *(.RamFunc) *(.RamFunc*)
        . = ALIGN(4);
        _edata = .;
    } >RAM1 AT> FLASH
    /* the update's last word after everything the image carries, .data's copy included */
    .ota_region_end : { . = ALIGN(4); KEEP(*(TAG_OTA_END)) . = ALIGN(4); } >FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss) *(.bss*) *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } >RAM1
    .heap (NOLOAD) :
    {
        . = ALIGN(8);
        _heap_start = .;
        . = . + _heap_size;
        _heap_end = .;
        . = . + _stack_size;
        . = ALIGN(8);
    } >RAM1

    MAPPING_TABLE (NOLOAD) : { *(MAPPING_TABLE) } >RAM_SHARED
    MB_MEM1 (NOLOAD) : { *(MB_MEM1) } >RAM_SHARED
    /* zeroed by ST's startup */
    MB_MEM2 (NOLOAD) : { _sMB_MEM2 = .; *(MB_MEM2) _eMB_MEM2 = .; } >RAM_SHARED

    .ARM.attributes 0 : { *(.ARM.attributes) }
}
