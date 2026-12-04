# ORBIT

<p align="center">
    <img src="assets/orbit_dark-monochrome-outlined-logo-transparent.svg" alt="ORBIT" width="200">
</p>

**ORBIT** is a VM-based operating system designed for resource efficiency, portability and reimplementability.

Logo by [Abderahmane Djaker](https://salad.lain.ch/).

> [!WARNING]
> Both the project and the documentation are still a work in progress and are a subject to change.

## Principles & Goals

**ORBIT** is designed with the following ideas in mind:

### Run everywhere

**ORBIT** should be as lightweight as possible, and as portable as possible, the endgoal is to achieve a platform that can run on both a PC and an ESP32, and run the same applications on both.

### Be independent

**ORBIT** should be completely independent from any 3rd party projects, this doesn't mean that we won't have any dependencies, but rather we'll ensure that the project doesn't stay locked into a particular vendor, so a third party dependency should meet at least one of the following criteria:

- Be minimal and small enough to be rewriteable.
- Have a well-defined specification to allow for reimplementability.

### Be easy to understand

The platform should have a simple and well-documented architecture, avoid any over-engineered technical decisions.

### Be easy to use

The platform should have a graphical user interface that is accessible, easy to read, navigate and use.

## Credits

- [MEK Sans font](https://www.mek.gallery/mektype) by [Michael Alexander](https://mektxt.com/).
- [libtest](./LIBS/libtest.h) by [Abderahmane Djaker](https://salad.lain.ch/).
- [chibicc](https://github.com/rui314/chibicc) by [Rui Ueyama](https://github.com/rui314).
