# OASM

This repo contains OASM, an assembler for ORBIT's bytecode.

## Constant payloads

A constant can provide one sequence of bytes for both hosts, or two equal-length
sequences in little-endian and big-endian order.

```asm
.const message "ORBIT"
.const word 0x78563412, 0x12345678
```

The loader selects the payload for the host. The name and `sizeof` refer to the
same address and size on both hosts. A native word load from `word` returns
`0x12345678`.
