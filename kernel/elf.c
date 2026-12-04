/*
 * elf.c — load a static ELF64 executable into a user address space.
 *
 * Only what our user programs need: ET_EXEC for AArch64, PT_LOAD segments
 * starting on page boundaries (user/user.ld guarantees it). Each segment
 * gets fresh zeroed pages, so the bss part (memsz > filesz) needs no extra
 * work. The image is untrusted input, so every offset and size is checked
 * before use.
 */
#include <kernel/arch.h>
#include <kernel/page.h>
#include <kernel/proc.h>
#include <kernel/string.h>

#define ET_EXEC         2
#define EM_AARCH64      183
#define PT_LOAD         1
#define PF_X            1
#define PF_W            2
#define PF_R            4

struct elf64_ehdr {
        u8  ident[16];          /* magic, class, byte order, ... */
        u16 type;
        u16 machine;
        u32 version;
        u64 entry;
        u64 phoff;              /* program header table offset */
        u64 shoff;
        u32 flags;
        u16 ehsize;
        u16 phentsize;
        u16 phnum;
        u16 shentsize;
        u16 shnum;
        u16 shstrndx;
};

struct elf64_phdr {
        u32 type;
        u32 flags;
        u64 offset;             /* where the segment's bytes are in the file */
        u64 vaddr;
        u64 paddr;
        u64 filesz;
        u64 memsz;
        u64 align;
};

static bool header_ok(const struct elf64_ehdr *eh, size_t size)
{
        return size >= sizeof(*eh) &&
               memcmp(eh->ident, "\177ELF", 4) == 0 &&
               eh->ident[4] == 2 &&             /* ELFCLASS64 */
               eh->ident[5] == 1 &&             /* little-endian */
               eh->type == ET_EXEC && eh->machine == EM_AARCH64 &&
               eh->phentsize == sizeof(struct elf64_phdr) &&
               eh->phoff % 8 == 0 && eh->phoff <= size &&
               eh->phnum <= (size - eh->phoff) / sizeof(struct elf64_phdr);
}

static int load_segment(struct arch_as *as, const u8 *image, size_t size,
                        const struct elf64_phdr *ph)
{
        const uintptr_t limit = ARCH_USER_TOP - USER_STACK_PAGES * PAGE_SIZE;
        unsigned flags = VM_USER;

        if (ph->filesz > ph->memsz || ph->offset > size ||
            ph->filesz > size - ph->offset ||
            ph->vaddr % PAGE_SIZE || ph->vaddr < ARCH_USER_BASE ||
            ph->vaddr > limit || ph->memsz > limit - ph->vaddr)
                return -1;
        if (ph->flags & PF_R)
                flags |= VM_READ;
        if (ph->flags & PF_W)
                flags |= VM_WRITE;
        if (ph->flags & PF_X)
                flags |= VM_EXEC;

        for (u64 off = 0; off < ph->memsz; off += PAGE_SIZE) {
                u8 *page = page_alloc();        /* zeroed */
                if (!page)
                        return -1;
                if (off < ph->filesz) {
                        u64 n = ph->filesz - off;
                        memcpy(page, image + ph->offset + off,
                               n < PAGE_SIZE ? n : PAGE_SIZE);
                }
                if (flags & VM_EXEC)
                        arch_sync_code(page, PAGE_SIZE);
                /* Fails for W+X segments and overlaps; as owns page if OK. */
                if (arch_as_map(as, ph->vaddr + off, (uintptr_t)page, flags)) {
                        page_free(page);
                        return -1;
                }
        }
        return 0;
}

int elf_load(struct arch_as *as, const void *image, size_t size,
             uintptr_t *entry)
{
        const struct elf64_ehdr *eh = image;

        if ((uintptr_t)image % 8 || !header_ok(eh, size))
                return -1;

        const struct elf64_phdr *ph =
                (const struct elf64_phdr *)((const u8 *)image + eh->phoff);
        bool loaded = false;

        for (unsigned i = 0; i < eh->phnum; i++) {
                if (ph[i].type != PT_LOAD || ph[i].memsz == 0)
                        continue;
                if (load_segment(as, image, size, &ph[i]) != 0)
                        return -1;
                loaded = true;
        }

        uintptr_t pa;
        if (!loaded || !arch_as_translate(as, eh->entry, VM_READ, &pa))
                return -1;              /* entry must be mapped */
        *entry = eh->entry;
        return 0;
}
