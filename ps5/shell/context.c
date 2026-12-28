/* getcontext, makecontext and swapcontext, which Size Matters runs its threads with (OpenRAC's rac5-ntsc/host/threads.c): the console
 * names some of them and has no working ones for an app. Only what that needs: a stack each, and going from one to another. The place of
 * the stack pointer is the first word of the ucontext_t, which nothing else reads. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdlib.h>
#include <ucontext.h>

int getcontext(ucontext_t *c) { (void)c; return 0; }

static __attribute__((used)) void openrac_context_over(ucontext_t *c)
{
    extern int swapcontext(ucontext_t *, const ucontext_t *);
    if (c->uc_link) swapcontext(c, c->uc_link);
    abort();
}

__attribute__((naked, used)) static void openrac_context_first(void)
{
    __asm__("callq *%r12\n movq %r13, %rdi\n callq openrac_context_over\n ud2");
}

void makecontext(ucontext_t *c, void (*run)(void), int argc, ...)
{
    (void)argc;     /* never any here */
    uint64_t *s = (uint64_t *)(((uintptr_t)c->uc_stack.ss_sp + c->uc_stack.ss_size) & ~(uintptr_t)15);
    *--s = 0;                                       /* the end of a backtrace */
    *--s = 0;
    *--s = (uint64_t)(uintptr_t)openrac_context_first;
    *--s = 0;                                       /* rbp */
    *--s = 0;                                       /* rbx */
    *--s = (uint64_t)(uintptr_t)run;                /* r12 */
    *--s = (uint64_t)(uintptr_t)c;                  /* r13 */
    *--s = 0;                                       /* r14 */
    *--s = 0;                                       /* r15 */
    --s;
    __asm__("stmxcsr (%0)\n fnstcw 4(%0)" : : "r"(s) : "memory");
    *(uint64_t **)(void *)c = s;
}

__attribute__((naked)) int swapcontext(ucontext_t *from, const ucontext_t *to)
{
    __asm__("pushq %rbp\n pushq %rbx\n pushq %r12\n pushq %r13\n pushq %r14\n pushq %r15\n subq $8, %rsp\n"
            "stmxcsr (%rsp)\n fnstcw 4(%rsp)\n movq %rsp, (%rdi)\n"
            "movq (%rsi), %rsp\n ldmxcsr (%rsp)\n fldcw 4(%rsp)\n"
            "addq $8, %rsp\n popq %r15\n popq %r14\n popq %r13\n popq %r12\n popq %rbx\n popq %rbp\n xorl %eax, %eax\n retq");
}
