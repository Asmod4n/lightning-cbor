# Writes foreign code: foreign_<KiB> runs the lines of 48 KiB of code, spread over <KiB> of code, in a fixed mixed
# order. So each size runs the same count of instructions and jumps, and only the count of lines differs.
import random

LINE, WORK = 64, 48
print('.text\n.globl foreign_0\n.type foreign_0,@function\n.p2align 6\nforeign_0: ret')
for kib in (4, 8, 12, 16, 24, 48):
    n = kib * 1024 // LINE
    order = list(range(n))
    random.Random(kib).shuffle(order)
    after = dict(zip(order, order[1:]))
    print(f'.globl foreign_{kib}\n.type foreign_{kib},@function\n.p2align 6')
    print(f'foreign_{kib}: movl ${WORK // kib}, %ecx\n jmp .L{kib}_{order[0]}\n.p2align 12')
    for i in range(n):
        print(f'.p2align 6\n.L{kib}_{i}:')
        if i in after:
            print(' addl $1, %eax\n' * 17 + f' jmp .L{kib}_{after[i]}')
        else:
            print(' addl $1, %eax\n' * 12 + f' decl %ecx\n jnz .L{kib}_{order[0]}\n ret')
print('.section .note.GNU-stack,"",@progbits')
