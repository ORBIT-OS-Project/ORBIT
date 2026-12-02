int main(void)
{
#if defined(BAD_JUMP)
    asm("jump 0");
#elif defined(BAD_LABEL)
    asm("jump .missing");
#elif defined(BAD_REGISTER)
    asm("mov 0, g0");
#elif defined(BAD_CONSTRAINT)
    asm("mov 0, r0" : :);
#else
    asm("wrong_opcode r0");
#endif
    return 0;
}
