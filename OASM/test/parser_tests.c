#include "libtest.h"
#include <assert.h>
#include <oasm.h>
#include <string.h>

TEST("Parse program directives")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".package \"demo\"\n.author \"Alice\"\n.entry main\n"
        ".version 0xA, 0b101\n.globals 255\n");
    oasm_status_t status = oasm_parse(&context);

    assert(status.status == OASM_OK);
    assert(!strcmp(context.program.package, "\"demo\""));
    assert(!strcmp(context.program.author, "\"Alice\""));
    assert(!strcmp(context.program.entry, "main"));
    assert(context.program.version.major == 10);
    assert(context.program.version.minor == 5);
    assert(context.program.globals == 255);
    oasm_context_deinit(&context);
}

TEST("Parse named integer value")
{
    oasm_context_t context = oasm_context_init_from_string(".equ LIMIT, 10\n");
    oasm_status_t status = oasm_parse(&context);
    ast_t *binding = context.program.first;

    assert(status.status == OASM_OK);
    assert(binding != NULL && binding->type == AST_NODE_EQU);
    assert(!strcmp(binding->data.binding.name, "LIMIT"));
    assert(binding->data.binding.value != NULL);
    assert(binding->data.binding.value->type == AST_NODE_INTEGER);
    assert(!strcmp(binding->data.binding.value->data.text, "10"));
    oasm_context_deinit(&context);
}

TEST("Parse string constant")
{
    oasm_context_t context = oasm_context_init_from_string(".const greeting \"hello\"\n");
    oasm_status_t status = oasm_parse(&context);
    ast_t *constant = context.program.first;

    assert(status.status == OASM_OK);
    assert(constant != NULL && constant->type == AST_NODE_CONST);
    assert(constant->data.binding.value != NULL);
    assert(constant->data.binding.value->type == AST_NODE_STRING);
    assert(!strcmp(constant->data.binding.value->data.text, "\"hello\""));
    oasm_context_deinit(&context);
}

TEST("Parse function header fields in any order")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".func main, returns=1, regs=2, args=0\n.end\n");
    oasm_status_t status = oasm_parse(&context);
    ast_t *function = context.program.first;

    assert(status.status == OASM_OK);
    assert(function != NULL && function->type == AST_NODE_FUNC);
    assert(!strcmp(function->data.function.name, "main"));
    assert(function->data.function.args == 0);
    assert(function->data.function.regs == 2);
    assert(function->data.function.returns == 1);
    oasm_context_deinit(&context);
}

TEST("Parse instruction operands")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".func main, args=0, regs=1, returns=0\n"
        "mov 40, r0\nmov target, g0\nmov -3.5, r0\n.end\n");
    oasm_status_t status = oasm_parse(&context);
    ast_t *instruction;
    ast_t *operand;

    assert(status.status == OASM_OK);
    assert(context.program.first != NULL && context.program.first->type == AST_NODE_FUNC);
    instruction = context.program.first->data.function.body;
    assert(instruction != NULL && instruction->type == AST_NODE_INSTR);
    assert(!strcmp(instruction->data.instruction.mnemonic, "mov"));
    operand = instruction->data.instruction.operands;
    assert(operand != NULL && operand->type == AST_NODE_INTEGER);
    assert(!strcmp(operand->data.text, "40"));
    operand = operand->next_sibling;
    assert(operand != NULL && operand->type == AST_NODE_LOCAL_REGISTER);
    assert(operand->data.value == 0);
    instruction = instruction->next_sibling;
    assert(instruction != NULL && instruction->type == AST_NODE_INSTR);
    operand = instruction->data.instruction.operands;
    assert(operand != NULL && operand->type == AST_NODE_IDENTIFIER);
    assert(!strcmp(operand->data.text, "target"));
    operand = operand->next_sibling;
    assert(operand != NULL && operand->type == AST_NODE_GLOBAL_REGISTER);
    assert(operand->data.value == 0);
    instruction = instruction->next_sibling;
    assert(instruction != NULL && instruction->type == AST_NODE_INSTR);
    operand = instruction->data.instruction.operands;
    assert(operand != NULL && operand->type == AST_NODE_FLOAT);
    assert(!strcmp(operand->data.text, "-3.5"));
    oasm_context_deinit(&context);
}

TEST("Parse label, typed instruction, and local label operand")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".func main, args=0, regs=1, returns=0\n"
        ".loop:\n"
        "jlt.i32 r0, LIMIT, .loop\n"
        ".end\n");
    oasm_status_t status = oasm_parse(&context);
    ast_t *label;
    ast_t *instruction;
    ast_t *operand;

    assert(status.status == OASM_OK);
    assert(context.program.first != NULL && context.program.first->type == AST_NODE_FUNC);
    label = context.program.first->data.function.body;
    assert(label != NULL && label->type == AST_NODE_LABEL);
    assert(!strcmp(label->data.text, "loop"));
    instruction = label->next_sibling;
    assert(instruction != NULL && instruction->type == AST_NODE_INSTR);
    assert(!strcmp(instruction->data.instruction.mnemonic, "jlt"));
    assert(!strcmp(instruction->data.instruction.suffix, "i32"));
    operand = instruction->data.instruction.operands;
    assert(operand != NULL && operand->type == AST_NODE_LOCAL_REGISTER);
    operand = operand->next_sibling;
    assert(operand != NULL && operand->type == AST_NODE_IDENTIFIER);
    operand = operand->next_sibling;
    assert(operand != NULL && operand->type == AST_NODE_LOCAL_LABEL);
    assert(!strcmp(operand->data.text, "loop"));
    oasm_context_deinit(&context);
}

TEST("Parse inline label and signed integer")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".func main, args=0, regs=1, returns=0\n"
        ".loop: mov -7, r0\n.end\n");
    oasm_status_t status = oasm_parse(&context);
    ast_t *label;
    ast_t *instruction;

    assert(status.status == OASM_OK);
    assert(context.program.first != NULL && context.program.first->type == AST_NODE_FUNC);
    label = context.program.first->data.function.body;
    assert(label != NULL && label->type == AST_NODE_LABEL);
    instruction = label->next_sibling;
    assert(instruction != NULL && instruction->type == AST_NODE_INSTR);
    assert(instruction->data.instruction.operands != NULL);
    assert(instruction->data.instruction.operands->type == AST_NODE_INTEGER);
    assert(!strcmp(instruction->data.instruction.operands->data.text, "-7"));
    oasm_context_deinit(&context);
}

TEST("Report unknown directive")
{
    oasm_context_t context = oasm_context_init_from_string(".unknown value\n");
    oasm_status_t status = oasm_parse(&context);

    assert(status.status == OASM_ERROR);
    assert(status.line == 1 && status.column == 2);
    assert(!strcmp(status.message, "unknown directive"));
    oasm_context_deinit(&context);
}

TEST("Report duplicate function field")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".func main, args=0, args=1, regs=2, returns=0\n.end\n");
    oasm_status_t status = oasm_parse(&context);

    assert(status.status == OASM_ERROR);
    assert(!strcmp(status.message, "duplicate function field"));
    oasm_context_deinit(&context);
}

TEST("Report 32-bit field overflow")
{
    oasm_context_t context = oasm_context_init_from_string(".globals 4294967296\n");
    oasm_status_t status = oasm_parse(&context);

    assert(status.status == OASM_ERROR);
    assert(!strcmp(status.message, "integer is out of range for a 32-bit field"));
    oasm_context_deinit(&context);
}

TEST("Report trailing operand comma")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".func main, args=0, regs=1, returns=0\nmov r0,\n.end\n");
    oasm_status_t status = oasm_parse(&context);

    assert(status.status == OASM_ERROR);
    assert(status.line == 2 && status.column == 8);
    assert(!strcmp(status.message, "expected an operand"));
    oasm_context_deinit(&context);
}

TEST("Report missing function end")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".func main, args=0, regs=1, returns=0\nexit\n");
    oasm_status_t status = oasm_parse(&context);

    assert(status.status == OASM_ERROR);
    assert(!strcmp(status.message, "expected .end before end of file"));
    oasm_context_deinit(&context);
}
