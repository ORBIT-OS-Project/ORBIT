# OCC: ORBIT's C Compiler

This is a fork of [Rui Ueyama](https://github.com/rui314)'s [chibicc](https://github.com/rui314/chibicc), repurposed to target ORBIT's bytecode.

Build OCC with `make` and run the tests with `make test`. The `libtest.h` suite covers the compiler driver, preprocessing, and freestanding C programs. The runner assembles and executes the C programs in memory in the ORBIT VM.

```sh
make -C ../OASM
build/bin/occ -S -o app.oasm app.c
OASM=../OASM/build/bin/oasm build/bin/occ -o app.exe app.c
```

`-S` emits OASM source. The default mode assembles a single input into an ORBIT package, using `oasm` on `PATH` or the executable named by `OASM`. A C package starts at `main(void)`. Other functions can be emitted with `-S` for use in hand-written OASM.

The backend supports integer expressions up to 64 bits, 32-bit pointers, local arrays, `if`, loops, `goto`, and direct non-variadic calls. It passes arguments in consecutive VM register words starting at register 0 and returns results in register 0 or registers 0–1. Function symbols start with `occ_`, and bytes outside ASCII letters and digits are escaped as an underscore followed by two hexadecimal digits.

Global objects, floating-point expressions, aggregate values other than local arrays, indirect calls, `switch`, and separate compilation are pending.

Feel free to [support Rui's work](https://github.com/sponsors/rui314)!
