/* Boehm on AArch64 uses the limits of the writable data segment. */
SECTIONS {
  PROVIDE_HIDDEN(__data_start = ADDR(.data));
} INSERT BEFORE .data;
