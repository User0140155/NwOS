#include "nwos_internal.h"

#define LN_MAX_OBJECTS 12
#define LN_MAX_SECTIONS 96
#define LN_MAX_GLOBALS 4096
#define LN_MAX_RELOCS 131072
#define LN_MAX_OBJECT_SIZE (4u * 1024u * 1024u)
#define LN_MAX_IMAGE (10u * 1024u * 1024u)
#define LN_NWO_MAX_IMAGE 0x200000u
#define LN_ELF_IMAGE_BASE 0x400000ull
#define LN_ELF_FILE_OFFSET 0x1000ull
#define LN_ELF_VA_BASE (LN_ELF_IMAGE_BASE + LN_ELF_FILE_OFFSET)
#define LN_PAGE_SIZE 4096u

#define SHT_PROGBITS 1u
#define SHT_SYMTAB 2u
#define SHT_STRTAB 3u
#define SHT_RELA 4u
#define SHT_NOBITS 8u
#define SHT_REL 9u

#define SHF_WRITE 0x1u
#define SHF_ALLOC 0x2u
#define SHF_EXECINSTR 0x4u

#define SHN_UNDEF 0u
#define SHN_ABS 0xfff1u

#define STB_LOCAL 0u
#define STB_GLOBAL 1u
#define STB_WEAK 2u

#define STT_SECTION 3u
#define STT_FILE 4u

typedef struct
{
    uint8_t e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} __attribute__((packed)) LnEhdr;

typedef struct
{
    uint32_t sh_name;
    uint32_t sh_type;
    uint64_t sh_flags;
    uint64_t sh_addr;
    uint64_t sh_offset;
    uint64_t sh_size;
    uint32_t sh_link;
    uint32_t sh_info;
    uint64_t sh_addralign;
    uint64_t sh_entsize;
} __attribute__((packed)) LnShdr;

typedef struct
{
    uint32_t st_name;
    uint8_t st_info;
    uint8_t st_other;
    uint16_t st_shndx;
    uint64_t st_value;
    uint64_t st_size;
} __attribute__((packed)) LnSym;

typedef struct
{
    uint64_t r_offset;
    uint64_t r_info;
    int64_t r_addend;
} __attribute__((packed)) LnRela;

typedef struct
{
    uint64_t r_offset;
    uint64_t r_info;
} __attribute__((packed)) LnRel;

typedef struct
{
    unsigned char* data;
    unsigned int size;
    const LnEhdr* ehdr;
    const LnShdr* shdr;
    int shnum;
    signed char sec_class[LN_MAX_SECTIONS];
    uint32_t sec_off[LN_MAX_SECTIONS];
} LnObject;

typedef struct
{
    const char* name;
    uint64_t value;
    int absolute;
    int strong;
} LnGlobal;

static LnObject ln_objs[LN_MAX_OBJECTS];
static int ln_obj_count;
static uint64_t ln_base[4];
static uint64_t ln_size[4];
static LnGlobal ln_globals[LN_MAX_GLOBALS];
static int ln_global_count;
static uint32_t ln_relocs[LN_MAX_RELOCS];
static unsigned int ln_reloc_count;
static const char* ln_error;

static uint16_t ln_rd16(const unsigned char* p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t ln_rd32(const unsigned char* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t ln_rd64(const unsigned char* p)
{
    return (uint64_t)ln_rd32(p) | ((uint64_t)ln_rd32(p + 4) << 32);
}

static void ln_wr16(unsigned char* p, uint16_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static void ln_wr32(unsigned char* p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static void ln_wr64(unsigned char* p, uint64_t v)
{
    ln_wr32(p, (uint32_t)v);
    ln_wr32(p + 4, (uint32_t)(v >> 32));
}

static int ln_fail(const char* message)
{
    ln_error = message;
    return 0;
}

static void ln_zero(unsigned char* data, unsigned int size)
{
    unsigned int i;
    for (i = 0; i < size; i++)
        data[i] = 0;
}

static uint64_t ln_align16(uint64_t value)
{
    return (value + 15u) & ~15ull;
}

static int ln_section_class(const LnShdr* sh)
{
    if ((sh->sh_flags & SHF_ALLOC) == 0)
        return -1;
    if (sh->sh_type == SHT_NOBITS)
        return 3;
    if (sh->sh_flags & SHF_EXECINSTR)
        return 0;
    if (sh->sh_flags & SHF_WRITE)
        return 2;
    return 1;
}

static void ln_reset(void)
{
    int i;

    for (i = 0; i < ln_obj_count; i++)
    {
        if (ln_objs[i].data != 0)
        {
            pmm_free_pages((uintptr_t)ln_objs[i].data,
                           (ln_objs[i].size + LN_PAGE_SIZE - 1u) /
                           LN_PAGE_SIZE);
        }
        ln_objs[i].data = 0;
    }

    ln_obj_count = 0;
    ln_global_count = 0;
    ln_reloc_count = 0;
    ln_error = 0;

    for (i = 0; i < 4; i++)
    {
        ln_base[i] = 0;
        ln_size[i] = 0;
    }
}

static int ln_load_object(int index, const char* name)
{
    unsigned int size;
    uint64_t phys = 0;
    unsigned char* data;
    const LnEhdr* ehdr;
    const LnShdr* shdr;
    int i;

    if (index >= LN_MAX_OBJECTS)
        return ln_fail("Too many object files.");

    size = fs_get_file_size(name);
    if (size < sizeof(LnEhdr) || size > LN_MAX_OBJECT_SIZE)
        return ln_fail("Object file is missing or too large.");

    data = (unsigned char*)pmm_alloc_dma32(size, LN_PAGE_SIZE, &phys);
    if (data == 0)
        return ln_fail("Out of memory while reading object files.");

    if (!fs_read_binary(name, data, size))
    {
        pmm_free_pages((uintptr_t)data,
                       (size + LN_PAGE_SIZE - 1u) / LN_PAGE_SIZE);
        return ln_fail("Could not read an object file.");
    }

    ehdr = (const LnEhdr*)data;

    if (ehdr->e_ident[0] != 0x7F || ehdr->e_ident[1] != 'E' ||
        ehdr->e_ident[2] != 'L' || ehdr->e_ident[3] != 'F' ||
        ehdr->e_ident[4] != 2 || ehdr->e_ident[5] != 1 ||
        ehdr->e_type != 1 || ehdr->e_machine != 62 ||
        ehdr->e_shentsize != sizeof(LnShdr))
    {
        pmm_free_pages((uintptr_t)data,
                       (size + LN_PAGE_SIZE - 1u) / LN_PAGE_SIZE);
        return ln_fail("Not an ELF64 x86-64 relocatable object.");
    }

    if (ehdr->e_shnum == 0 || ehdr->e_shnum > LN_MAX_SECTIONS ||
        ehdr->e_shoff > size ||
        (uint64_t)ehdr->e_shnum * sizeof(LnShdr) >
            (uint64_t)size - ehdr->e_shoff)
    {
        pmm_free_pages((uintptr_t)data,
                       (size + LN_PAGE_SIZE - 1u) / LN_PAGE_SIZE);
        return ln_fail("Object has an invalid section table.");
    }

    shdr = (const LnShdr*)(data + ehdr->e_shoff);

    for (i = 0; i < (int)ehdr->e_shnum; i++)
    {
        const LnShdr* sh = &shdr[i];

        if (sh->sh_type == SHT_NOBITS || sh->sh_size == 0)
            continue;

        if (sh->sh_offset > size ||
            sh->sh_size > (uint64_t)size - sh->sh_offset)
        {
            pmm_free_pages((uintptr_t)data,
                           (size + LN_PAGE_SIZE - 1u) / LN_PAGE_SIZE);
            return ln_fail("Object section extends past end of file.");
        }
    }

    ln_objs[index].data = data;
    ln_objs[index].size = size;
    ln_objs[index].ehdr = ehdr;
    ln_objs[index].shdr = shdr;
    ln_objs[index].shnum = (int)ehdr->e_shnum;

    return 1;
}

static int ln_layout(void)
{
    int i;
    int c;

    for (i = 0; i < ln_obj_count; i++)
    {
        LnObject* obj = &ln_objs[i];
        int s;

        for (s = 0; s < obj->shnum; s++)
        {
            const LnShdr* sh = &obj->shdr[s];
            int cls = ln_section_class(sh);

            obj->sec_class[s] = (signed char)cls;
            obj->sec_off[s] = 0;

            if (cls < 0)
                continue;

            ln_size[cls] = ln_align16(ln_size[cls]);
            obj->sec_off[s] = (uint32_t)ln_size[cls];
            ln_size[cls] += sh->sh_size;
        }
    }

    ln_base[0] = 0;
    for (c = 1; c < 4; c++)
        ln_base[c] = ln_align16(ln_base[c - 1] + ln_size[c - 1]);

    return 1;
}

static int ln_sym_value(const LnObject* obj, const LnSym* sym,
                        uint64_t vbase, uint64_t* value, int* absolute)
{
    int cls;

    if (sym->st_shndx == SHN_ABS)
    {
        *value = sym->st_value;
        *absolute = 1;
        return 1;
    }

    if (sym->st_shndx == SHN_UNDEF || sym->st_shndx >= obj->shnum)
        return 0;

    cls = obj->sec_class[sym->st_shndx];

    if (cls < 0)
    {
        *value = sym->st_value;
        *absolute = 1;
        return 1;
    }

    *value = vbase + ln_base[cls] + obj->sec_off[sym->st_shndx] +
             sym->st_value;
    *absolute = 0;
    return 1;
}

static int ln_add_global(const char* name, uint64_t value,
                         int absolute, int strong)
{
    int i;

    for (i = 0; i < ln_global_count; i++)
    {
        if (strcmp(ln_globals[i].name, name) == 0)
        {
            if (ln_globals[i].strong && strong)
                return ln_fail("Two objects define the same global symbol.");

            if (strong && !ln_globals[i].strong)
            {
                ln_globals[i].value = value;
                ln_globals[i].absolute = absolute;
                ln_globals[i].strong = 1;
            }
            return 1;
        }
    }

    if (ln_global_count >= LN_MAX_GLOBALS)
        return ln_fail("Too many global symbols.");

    ln_globals[ln_global_count].name = name;
    ln_globals[ln_global_count].value = value;
    ln_globals[ln_global_count].absolute = absolute;
    ln_globals[ln_global_count].strong = strong;
    ln_global_count++;
    return 1;
}

static int ln_build_globals(uint64_t vbase)
{
    int i;

    for (i = 0; i < ln_obj_count; i++)
    {
        const LnObject* obj = &ln_objs[i];
        int s;

        for (s = 0; s < obj->shnum; s++)
        {
            const LnShdr* sh = &obj->shdr[s];
            const LnSym* syms;
            const char* strtab;
            unsigned int count;
            unsigned int k;

            if (sh->sh_type != SHT_SYMTAB || sh->sh_link >= obj->shnum)
                continue;

            if (obj->shdr[sh->sh_link].sh_type != SHT_STRTAB)
                continue;

            syms = (const LnSym*)(obj->data + sh->sh_offset);
            strtab = (const char*)(obj->data +
                                   obj->shdr[sh->sh_link].sh_offset);
            count = (unsigned int)(sh->sh_size / sizeof(LnSym));

            for (k = 0; k < count; k++)
            {
                const LnSym* sym = &syms[k];
                unsigned int bind = sym->st_info >> 4;
                unsigned int type = sym->st_info & 0x0Fu;
                const char* name;
                uint64_t value;
                int absolute;

                if (bind != STB_GLOBAL && bind != STB_WEAK)
                    continue;
                if (type == STT_SECTION || type == STT_FILE)
                    continue;
                if (sym->st_shndx == SHN_UNDEF)
                    continue;

                name = strtab + sym->st_name;
                if (name[0] == '\0')
                    continue;

                if (!ln_sym_value(obj, sym, vbase, &value, &absolute))
                    continue;

                if (!ln_add_global(name, value, absolute,
                                   bind == STB_GLOBAL))
                    return 0;
            }
        }
    }

    return 1;
}

static int ln_lookup_global(const char* name, uint64_t* value, int* absolute)
{
    int i;

    for (i = 0; i < ln_global_count; i++)
    {
        if (strcmp(ln_globals[i].name, name) == 0)
        {
            *value = ln_globals[i].value;
            *absolute = ln_globals[i].absolute;
            return 1;
        }
    }

    return 0;
}

static int ln_find_entry(uint64_t vbase, uint64_t* entry)
{
    int i;
    uint64_t found = 0;
    int have = 0;

    for (i = 0; i < ln_obj_count; i++)
    {
        const LnObject* obj = &ln_objs[i];
        int s;

        for (s = 0; s < obj->shnum; s++)
        {
            const LnShdr* sh = &obj->shdr[s];
            const LnSym* syms;
            const char* strtab;
            unsigned int count;
            unsigned int k;

            if (sh->sh_type != SHT_SYMTAB || sh->sh_link >= obj->shnum)
                continue;
            if (obj->shdr[sh->sh_link].sh_type != SHT_STRTAB)
                continue;

            syms = (const LnSym*)(obj->data + sh->sh_offset);
            strtab = (const char*)(obj->data +
                                   obj->shdr[sh->sh_link].sh_offset);
            count = (unsigned int)(sh->sh_size / sizeof(LnSym));

            for (k = 0; k < count; k++)
            {
                const LnSym* sym = &syms[k];
                uint64_t value;
                int absolute;
                unsigned int bind;

                if (sym->st_shndx == SHN_UNDEF)
                    continue;
                if (strcmp(strtab + sym->st_name, "_start") != 0)
                    continue;
                if (!ln_sym_value(obj, sym, vbase, &value, &absolute))
                    continue;

                bind = sym->st_info >> 4;

                if (!have || bind == STB_GLOBAL || bind == STB_WEAK)
                {
                    found = value;
                    have = 1;
                }
            }
        }
    }

    if (!have)
        return ln_fail("No _start symbol was found.");

    *entry = found;
    return 1;
}

static int ln_add_reloc(unsigned int offset, unsigned int type)
{
    if (ln_reloc_count >= LN_MAX_RELOCS)
        return ln_fail("Too many relocations.");
    if (offset >= 0x40000000u)
        return ln_fail("Relocation offset is out of range.");

    ln_relocs[ln_reloc_count++] = (type << 30) | offset;
    return 1;
}

static int ln_apply_relocations(uint64_t vbase, unsigned char* image,
                                unsigned int image_size, int want_elf)
{
    int i;

    for (i = 0; i < ln_obj_count; i++)
    {
        const LnObject* obj = &ln_objs[i];
        int s;

        for (s = 0; s < obj->shnum; s++)
        {
            const LnShdr* sh = &obj->shdr[s];
            const LnShdr* symtab_sh;
            const LnSym* syms;
            const char* strtab;
            unsigned int sym_count;
            unsigned int rel_count;
            unsigned int rel_size;
            int target_cls;
            uint64_t target_base;
            unsigned char* p;
            unsigned int k;

            if (sh->sh_type != SHT_RELA && sh->sh_type != SHT_REL)
                continue;
            if (sh->sh_info >= (uint32_t)obj->shnum)
                continue;

            target_cls = obj->sec_class[sh->sh_info];
            if (target_cls < 0 || target_cls == 3)
                continue;

            if (sh->sh_link >= (uint32_t)obj->shnum)
                return ln_fail("Relocation section has an invalid symbol table.");
            symtab_sh = &obj->shdr[sh->sh_link];
            if (symtab_sh->sh_type != SHT_SYMTAB ||
                symtab_sh->sh_link >= (uint32_t)obj->shnum)
                return ln_fail("Relocation section has an invalid symbol table.");
            if (obj->shdr[symtab_sh->sh_link].sh_type != SHT_STRTAB)
                return ln_fail("Symbol table has an invalid string table.");

            syms = (const LnSym*)(obj->data + symtab_sh->sh_offset);
            sym_count = (unsigned int)(symtab_sh->sh_size / sizeof(LnSym));
            strtab = (const char*)(obj->data +
                                   obj->shdr[symtab_sh->sh_link].sh_offset);

            rel_size = (sh->sh_type == SHT_RELA) ? sizeof(LnRela) : sizeof(LnRel);
            rel_count = (unsigned int)(sh->sh_size / rel_size);
            target_base = ln_base[target_cls] + obj->sec_off[sh->sh_info];
            p = obj->data + sh->sh_offset;

            for (k = 0; k < rel_count; k++)
            {
                uint64_t offset;
                uint64_t info;
                uint32_t type;
                uint32_t sym_index;
                const LnSym* sym;
                uint64_t S;
                int absolute = 0;
                int64_t A = 0;
                uint64_t place_offset;
                unsigned char* place;

                if (sh->sh_type == SHT_RELA)
                {
                    const LnRela* rel = (const LnRela*)p;
                    offset = rel->r_offset;
                    info = rel->r_info;
                    A = rel->r_addend;
                    p += sizeof(LnRela);
                }
                else
                {
                    const LnRel* rel = (const LnRel*)p;
                    offset = rel->r_offset;
                    info = rel->r_info;
                    p += sizeof(LnRel);
                }

                type = (uint32_t)(info & 0xFFFFFFFFu);
                sym_index = (uint32_t)(info >> 32);

                if (type == 0)
                    continue;
                if (sym_index >= sym_count)
                    return ln_fail("Relocation references a bad symbol.");

                sym = &syms[sym_index];

                if (sym->st_shndx == SHN_UNDEF)
                {
                    const char* name = strtab + sym->st_name;

                    if (!ln_lookup_global(name, &S, &absolute))
                        return ln_fail("Undefined external symbol.");
                }
                else
                {
                    if (!ln_sym_value(obj, sym, vbase, &S, &absolute))
                        return ln_fail("Relocation references an invalid symbol.");
                }

                place_offset = target_base + offset;
                place = image + place_offset;

                if (sh->sh_type == SHT_REL)
                {
                    if (type == 1 || type == 24)
                        A = (int64_t)ln_rd64(place);
                    else
                        A = (int64_t)(int32_t)ln_rd32(place);
                }

                switch (type)
                {
                    case 1: /* R_X86_64_64 */
                        if (place_offset + 8u > image_size)
                            return ln_fail("64-bit relocation is out of range.");
                        ln_wr64(place, S + (uint64_t)A);
                        if (!want_elf && !absolute)
                        {
                            if (!ln_add_reloc((unsigned int)place_offset, 1))
                                return 0;
                        }
                        break;

                    case 2: /* R_X86_64_PC32 */
                    case 4: /* R_X86_64_PLT32 */
                        if (place_offset + 4u > image_size)
                            return ln_fail("32-bit relocation is out of range.");
                        {
                            uint64_t P = vbase + place_offset;
                            ln_wr32(place, (uint32_t)(S + (uint64_t)A - P));
                        }
                        break;

                    case 10: /* R_X86_64_32 */
                    case 11: /* R_X86_64_32S */
                        if (place_offset + 4u > image_size)
                            return ln_fail("32-bit relocation is out of range.");
                        ln_wr32(place, (uint32_t)(S + (uint64_t)A));
                        if (!want_elf && !absolute)
                        {
                            if (!ln_add_reloc((unsigned int)place_offset, 2))
                                return 0;
                        }
                        break;

                    case 24: /* R_X86_64_PC64 */
                        if (place_offset + 8u > image_size)
                            return ln_fail("64-bit relocation is out of range.");
                        {
                            uint64_t P = vbase + place_offset;
                            ln_wr64(place, S + (uint64_t)A - P);
                        }
                        break;

                    default:
                        return ln_fail("Unsupported relocation type (use 64/PC32/PLT32/32/32S/PC64).");
                }
            }
        }
    }

    return 1;
}

static void ln_free_objects(void)
{
    int i;

    for (i = 0; i < ln_obj_count; i++)
    {
        if (ln_objs[i].data != 0)
        {
            pmm_free_pages((uintptr_t)ln_objs[i].data,
                           (ln_objs[i].size + LN_PAGE_SIZE - 1u) /
                           LN_PAGE_SIZE);
            ln_objs[i].data = 0;
        }
    }

    ln_obj_count = 0;
}

static void ln_write_nwo_header(unsigned char* header, unsigned int image_size,
                                unsigned int bss_size, unsigned int entry,
                                unsigned int reloc_count)
{
    static const unsigned char magic[8] = { 'N', 'W', 'O', '6', '4', 0, 0, 0 };
    int i;

    ln_zero(header, 64);

    for (i = 0; i < 8; i++)
        header[i] = magic[i];

    ln_wr32(header + 8, 1);
    ln_wr32(header + 16, (uint32_t)ln_size[0]);
    ln_wr32(header + 20, (uint32_t)(ln_size[1] + ln_size[2]));
    ln_wr32(header + 24, bss_size);
    ln_wr32(header + 28, entry);
    ln_wr32(header + 32, 64);
    ln_wr32(header + 36, image_size);
    ln_wr32(header + 44, reloc_count);
    ln_wr32(header + 48, 64u + image_size);
}

static void ln_write_elf_header(unsigned char* out, unsigned int total_size,
                                unsigned int image_size, unsigned int bss_size,
                                uint64_t entry)
{
    unsigned char* phdr;
    int i;

    ln_zero(out, 64);

    out[0] = 0x7F;
    out[1] = 'E';
    out[2] = 'L';
    out[3] = 'F';
    out[4] = 2; /* ELFCLASS64 */
    out[5] = 1; /* little endian */
    out[6] = 1; /* version */

    ln_wr16(out + 16, 2);  /* ET_EXEC */
    ln_wr16(out + 18, 62); /* EM_X86_64 */
    ln_wr32(out + 20, 1);  /* version */
    ln_wr64(out + 24, entry);
    ln_wr64(out + 32, 64); /* e_phoff */
    ln_wr64(out + 40, 0);  /* e_shoff */
    ln_wr32(out + 48, 0);  /* flags */
    ln_wr16(out + 52, 64); /* e_ehsize */
    ln_wr16(out + 54, 56); /* e_phentsize */
    ln_wr16(out + 56, 1);  /* e_phnum */

    phdr = out + 64;
    ln_zero(phdr, 56);
    ln_wr32(phdr + 0, 1); /* PT_LOAD */
    ln_wr32(phdr + 4, 7); /* RWX */
    ln_wr64(phdr + 8, 0); /* p_offset */
    ln_wr64(phdr + 16, LN_ELF_IMAGE_BASE);
    ln_wr64(phdr + 24, LN_ELF_IMAGE_BASE);
    ln_wr64(phdr + 32, total_size);
    ln_wr64(phdr + 40, (uint64_t)total_size + bss_size);
    ln_wr64(phdr + 48, LN_PAGE_SIZE);

    (void)image_size;
}

int link_native_objects(const char* const* objects, int object_count,
                        const char* output_name, int output_elf)
{
    unsigned int image_size = 0;
    unsigned int bss_size = 0;
    unsigned int total_size = 0;
    unsigned int offset;
    uint64_t vbase;
    uint64_t entry_value;
    uint64_t entry;
    uint64_t phys = 0;
    unsigned char* image = 0;
    unsigned char* out = 0;
    int i;
    int ok = 0;

    ln_reset();

    if (object_count <= 0 || object_count > LN_MAX_OBJECTS)
    {
        print_error("NwLink: invalid number of .o inputs.\n");
        return 0;
    }

    script_command_failed = 1;
    ln_obj_count = object_count;

    for (i = 0; i < object_count; i++)
    {
        if (!ln_load_object(i, objects[i]))
            goto done;
    }

    if (!ln_layout())
        goto done;

    image_size = (unsigned int)ln_base[3];
    bss_size = (unsigned int)ln_size[3];

    if (image_size == 0)
    {
        ln_fail("Objects contain no loadable sections.");
        goto done;
    }

    vbase = output_elf ? LN_ELF_VA_BASE : 0;

    if (!ln_build_globals(vbase))
        goto done;

    if (!ln_find_entry(vbase, &entry_value))
        goto done;

    if (entry_value < vbase || entry_value - vbase >= image_size)
    {
        ln_fail("_start is outside the loadable image.");
        goto done;
    }

    entry = entry_value - vbase;

    if (output_elf)
    {
        if ((uint64_t)LN_ELF_FILE_OFFSET + image_size + bss_size >
            LN_MAX_IMAGE)
        {
            ln_fail("Linked ELF image is too large.");
            goto done;
        }
    }
    else
    {
        if ((uint64_t)image_size + bss_size + 0x10000u > LN_NWO_MAX_IMAGE)
        {
            ln_fail("Linked NWO image is too large (limit is about 1.9 MiB).");
            goto done;
        }
    }

    image = (unsigned char*)pmm_alloc_dma32(image_size, LN_PAGE_SIZE, &phys);
    if (image == 0)
    {
        ln_fail("Out of memory for the linked image.");
        goto done;
    }

    ln_zero(image, image_size);

    for (i = 0; i < ln_obj_count; i++)
    {
        const LnObject* obj = &ln_objs[i];
        int s;

        for (s = 0; s < obj->shnum; s++)
        {
            const LnShdr* sh = &obj->shdr[s];
            int cls = obj->sec_class[s];

            if (cls < 0 || cls == 3 || sh->sh_size == 0)
                continue;

            memcpy(image + ln_base[cls] + obj->sec_off[s],
                   obj->data + sh->sh_offset,
                   (unsigned int)sh->sh_size);
        }
    }

    if (!ln_apply_relocations(vbase, image, image_size, output_elf))
        goto done;

    if (output_elf)
    {
        total_size = (unsigned int)LN_ELF_FILE_OFFSET + image_size;

        out = (unsigned char*)pmm_alloc_dma32(total_size, LN_PAGE_SIZE, &phys);
        if (out == 0)
        {
            ln_fail("Out of memory for the output file.");
            goto done;
        }

        ln_zero(out, total_size);
        ln_write_elf_header(out, total_size, image_size, bss_size,
                            vbase + entry);
        memcpy(out + LN_ELF_FILE_OFFSET, image, image_size);
    }
    else
    {
        total_size = 64u + image_size + ln_reloc_count * 4u;

        out = (unsigned char*)pmm_alloc_dma32(total_size, LN_PAGE_SIZE, &phys);
        if (out == 0)
        {
            ln_fail("Out of memory for the output file.");
            goto done;
        }

        ln_zero(out, total_size);
        ln_write_nwo_header(out, image_size, bss_size, (unsigned int)entry,
                            ln_reloc_count);
        memcpy(out + 64, image, image_size);

        offset = 64u + image_size;
        for (i = 0; i < (int)ln_reloc_count; i++)
        {
            ln_wr32(out + offset, ln_relocs[i]);
            offset += 4u;
        }
    }

    if (!fs_write_binary(output_name, out, total_size))
    {
        ln_fail("Could not write the output file.");
        goto done;
    }

    print_success("NwLink: created ");
    print(output_name);
    print(" (");
    print_int((int)total_size);
    print(" bytes).\n");
    script_command_failed = 0;
    ok = 1;

done:
    if (ln_error != 0)
        print_error(ln_error);

    if (out != 0)
        pmm_free_pages((uintptr_t)out,
                       (total_size + LN_PAGE_SIZE - 1u) / LN_PAGE_SIZE);
    if (image != 0)
        pmm_free_pages((uintptr_t)image,
                       (image_size + LN_PAGE_SIZE - 1u) / LN_PAGE_SIZE);

    ln_free_objects();
    return ok;
}
