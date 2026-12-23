// disasm: NWO virtual machine bytecode (NWOB)

// graphics, system and file opcodes
U0 OtherName(I64 op)
{
    if (op == 0x100) Print("?");
    else if (op == 0x08) Print("strcopy");
    else if (op == 0x09) Print("strcat");
    else if (op == 0x0A) Print("strfind");
    else if (op == 0x0E) Print("msize");
    else if (op == 0x0F) Print("memset");
    else if (op == 0x16) Print("memcpy");
    else if (op == 0x26) Print("window_loop");
    else if (op == 0x27) Print("circle");
    else if (op == 0x3B) Print("volatile");
    else if (op == 0x49) Print("strcmp");
    else if (op == 0x4A) Print("strncmp");
    else if (op == 0x53) Print("line_in");
    else if (op == 0x54) Print("in_store");
    else if (op == 0x60) Print("time");
    else if (op == 0x62) Print("getkey");
    else if (op == 0x63) Print("clear");
    else if (op == 0x64) Print("rect");
    else if (op == 0x65) Print("color_push");
    else if (op == 0x66) Print("color_pop");
    else if (op == 0x67) Print("sleep");
    else if (op == 0x68) Print("getkey_filter");
    else if (op == 0x69) Print("asm_hlt");
    else if (op == 0x6A) Print("draw_frame");
    else if (op == 0x6B) Print("draw_cube");
    else if (op == 0x6C) Print("draw_window");
    else if (op == 0x6D) Print("draw_text");
    else if (op == 0x6E) Print("mouse_x");
    else if (op == 0x6F) Print("mouse_y");
    else if (op == 0x75) Print("poweroff");
    else if (op == 0x76) Print("reboot");
    else if (op == 0x77) Print("mouse_buttons");
    else if (op == 0x78) Print("wallpaper");
    else if (op == 0x79) Print("draw_int");
    else if (op == 0x7A) Print("flush");
    else if (op == 0x7B) Print("draw_line");
    else if (op == 0x7C) Print("draw_tri");
    else if (op == 0x7D) Print("draw_cube3d");
    else if (op == 0x7E) Print("draw_line3d");
    else if (op == 0x7F) Print("draw_pyramid");
    else if (op == 0x90) Print("low_out8");
    else if (op == 0x91) Print("low_in8");
    else if (op == 0x92) Print("low_out16");
    else if (op == 0x93) Print("low_in16");
    else if (op == 0x94) Print("low_out32");
    else if (op == 0x95) Print("low_in32");
    else if (op == 0x96) Print("low_mem_write8");
    else if (op == 0x97) Print("low_mem_read8");
    else if (op == 0x98) Print("low_mem_write16");
    else if (op == 0x99) Print("low_mem_read16");
    else if (op == 0x9A) Print("low_mem_write32");
    else if (op == 0x9B) Print("low_mem_read32");
    else if (op == 0x9C) Print("low_cli");
    else if (op == 0x9D) Print("low_sti");
    else if (op == 0xA0) Print("fs_count");
    else if (op == 0xA1) Print("fs_name");
    else if (op == 0xA2) Print("fs_type");
    else if (op == 0xA3) Print("fs_size");
    else if (op == 0xA4) Print("fs_enter");
    else if (op == 0xA5) Print("fs_up");
    else if (op == 0xA6) Print("fs_path");
    else if (op == 0xA7) Print("ram_mb");
    else if (op == 0xA8) Print("uptime_sec");
    else if (op == 0xA9) Print("disk_kb");
    else if (op == 0xAA) Print("disk_files");
    else if (op == 0xAB) Print("time_hour");
    else if (op == 0xAC) Print("time_minute");
    else if (op == 0xAD) Print("time_second");
    else if (op == 0xAE) Print("tz_get");
    else if (op == 0xAF) Print("tz_set");
    else if (op == 0xB0) Print("cpu_load");
    else if (op == 0xB1) Print("gpu_load");
    else if (op == 0xB2) Print("cursor");
    else if (op == 0xB3) Print("fs_create");
    else if (op == 0xB4) Print("fs_delete");
    else if (op == 0xB5) Print("fs_write");
    else if (op == 0xB6) Print("fs_mkdir");
    else if (op == 0xB7) Print("buf_clear");
    else if (op == 0xB8) Print("buf_len");
    else if (op == 0xB9) Print("buf_put");
    else if (op == 0xBA) Print("buf_back");
    else if (op == 0xBB) Print("buf_text");
    else if (op == 0xBC) Print("buf_load");
    else if (op == 0xBD) Print("buf_save");
    else if (op == 0xBE) Print("pollkey");
    else if (op == 0xC0) Print("gradient");
    else if (op == 0xC1) Print("rgrad");
    else if (op == 0xC2) Print("glass");
    else if (op == 0xC3) Print("orb");
    else if (op == 0xC4) Print("ellipse");
    else if (op == 0xC5) Print("bubble");
    else if (op == 0xC6) Print("shi");
    else if (op == 0xC7) Print("shs");
    else if (op == 0xC8) Print("fs_rename");
    else if (op == 0xC9) Print("fs_nwo_gui");
    else if (op == 0xCA) Print("dialog_input");
    else if (op == 0xCB) Print("dialog_confirm");
    else if (op == 0xCC) Print("run_embedded");
    else if (op == 0xCD) Print("term_run");
    else if (op == 0xCE) Print("term_view");
    else if (op == 0xCF) Print("fs_props");
    else if (op == 0xD0) Print("gui_spawn");
    else if (op == 0xD1) Print("gui_geometry");
    else if (op == 0xD2) Print("gui_bg");
    else if (op == 0xD3) Print("gui_resizable");
    else if (op == 0xD4) Print("gui_label");
    else if (op == 0xD5) Print("gui_button");
    else if (op == 0xD6) Print("gui_entry");
    else if (op == 0xD7) Print("gui_destroy");
    else if (op == 0xD8) Print("gui_entry_get");
    else if (op == 0xD9) Print("gui_entry_scan");
    else if (op == 0xDA) Print("gui_on_enter");
    else if (op == 0xDB) Print("gui_image");
    else if (op == 0xE0) Print("image_draw");
    else if (op == 0xE1) Print("disk_count");
    else if (op == 0xE2) Print("disk_letter");
    else if (op == 0xE3) Print("disk_total_mb");
    else if (op == 0xE4) Print("disk_used_pct");
    else if (op == 0xE5) Print("disk_free_mb");
    else if (op == 0xE6) Print("disk_has_fs");
    else if (op == 0xE7) Print("drive_enter");
    else if (op == 0xE8) Print("disk_model");
    else if (op == 0xE9) Print("sin");
    else if (op == 0xEA) Print("cos");
    else if (op == 0xEB) Print("tex_load");
    else if (op == 0xEC) Print("tex_rect");
    else if (op == 0xED) Print("tex_column");
    else if (op == 0xEE) Print("tex_column_w");
    else if (op == 0xF5) Print("fs_read_text");
    else if (op == 0xF6) Print("etc_path");
    else if (op == 0xF7) Print("etc_file");
    else if (op == 0xF8) Print("mkdir_p");
    else
    {
        Print("op ");
        HexNum(op);
    }
}

U0 OpName(I64 op)
{
    if (op == 0x00) Print("nop");
    else if (op == 0x01) Print("abs");
    else if (op == 0x02) Print("sqrt");
    else if (op == 0x03) Print("pow");
    else if (op == 0x04) Print("to_int");
    else if (op == 0x05) Print("to_float");
    else if (op == 0x06) Print("to_bool");
    else if (op == 0x07) Print("strlen");
    else if (op == 0x0B) Print("strprint");
    else if (op == 0x0C) Print("malloc");
    else if (op == 0x0D) Print("free");
    else if (op == 0x10) Print("push.i64");
    else if (op == 0x11) Print("push.f64");
    else if (op == 0x12) Print("push.str");
    else if (op == 0x13) Print("push.chr");
    else if (op == 0x14) Print("push.bool");
    else if (op == 0x15) Print("pop");
    else if (op == 0x17) Print("push.i8");
    else if (op == 0x18) Print("push.i32");
    else if (op == 0x1A) Print("min");
    else if (op == 0x1B) Print("max");
    else if (op == 0x1C) Print("clamp");
    else if (op == 0x1D) Print("rand");
    else if (op == 0x1E) Print("streq");
    else if (op == 0x1F) Print("sgn");
    else if (op == 0x20) Print("load");
    else if (op == 0x21) Print("store");
    else if (op == 0x22) Print("declare");
    else if (op == 0x23) Print("declare.arr");
    else if (op == 0x24) Print("load.arr");
    else if (op == 0x25) Print("store.arr");
    else if (op == 0x30) Print("add");
    else if (op == 0x31) Print("sub");
    else if (op == 0x32) Print("mul");
    else if (op == 0x33) Print("div");
    else if (op == 0x34) Print("mod");
    else if (op == 0x35) Print("and");
    else if (op == 0x36) Print("or");
    else if (op == 0x37) Print("xor");
    else if (op == 0x38) Print("shl");
    else if (op == 0x39) Print("shr");
    else if (op == 0x3A) Print("not");
    else if (op == 0x40) Print("eq");
    else if (op == 0x41) Print("ne");
    else if (op == 0x42) Print("lt");
    else if (op == 0x43) Print("gt");
    else if (op == 0x44) Print("le");
    else if (op == 0x45) Print("ge");
    else if (op == 0x46) Print("land");
    else if (op == 0x47) Print("lor");
    else if (op == 0x48) Print("lnot");
    else if (op == 0x50) Print("out");
    else if (op == 0x51) Print("out.nl");
    else if (op == 0x52) Print("in");
    else if (op == 0x61) Print("color");
    else if (op == 0x71) Print("func.end");
    else if (op == 0x72) Print("call");
    else if (op == 0x73) Print("ret");
    else if (op == 0x74) Print("ret.void");
    else if (op == 0x80) Print("jmp");
    else if (op == 0x81) Print("jz");
    else if (op == 0x82) Print("jnz");
    else if (op == 0xF0) Print("sys3d");
    else if (op == 0xFF) Print("halt");
    else
        OtherName(op);
}

U0 NwobListing(I64 size)
{
    I64 base = 20;
    I64 end = base + U32At(8);
    I64 at = base;
    I64 op;
    I64 n;
    I64 i;
    if (end > size)
        end = size;
    Print("NWOB bytecode, version %d, code %d bytes", FByte(4), end - base);
    EndLine();
    while (at < end)
    {
        if (Quit == 1)
            return;
        Hex8(at - base);
        Print("  ");
        op = FByte(at);
        at = at + 1;
        if (op == 0x70)
        {
            // func.begin: u32 index, name, return type, parameters
            Print("func ");
            n = FByte(at + 4);
            i = 0;
            while (i < n)
            {
                PutChar(FByte(at + 5 + i));
                i = i + 1;
            }
            Print("  (#%d, %d params)", U32At(at), FByte(at + 6 + n));
            at = at + 7 + n + FByte(at + 6 + n) * 6;
        }
        else
        {
            OpName(op);
            if (op == 0x10)
            {
                Print(" %d", U32At(at));
                at = at + 8;
            }
            else if (op == 0x11)
            {
                Print(" (double)");
                at = at + 8;
            }
            else if (op == 0x12)
            {
                n = FByte(at);
                Print(" \"");
                i = 0;
                while (i < n)
                {
                    if (FByte(at + 1 + i) >= 32)
                        PutChar(FByte(at + 1 + i));
                    else
                        Print(".");
                    i = i + 1;
                }
                Print("\"");
                at = at + 1 + n;
            }
            else if (op == 0x13 || op == 0x18)
            {
                Print(" %d", U32At(at));
                at = at + 4;
            }
            else if (op == 0x14 || op == 0x17 || op == 0xF0)
            {
                Print(" %d", FByte(at));
                at = at + 1;
            }
            else if (op == 0x20 || op == 0x21 || op == 0x24 || op == 0x25)
            {
                Print(" [%d]", U32At(at));
                at = at + 4;
            }
            else if (op == 0x22)
            {
                Print(" [%d] type %d", U32At(at), FByte(at + 4));
                at = at + 5;
            }
            else if (op == 0x23)
            {
                Print(" [%d]", U32At(at));
                at = at + 9;
            }
            else if (op == 0x72)
            {
                Print(" #%d, %d args", U32At(at), U32At(at + 4));
                at = at + 8;
            }
            else if (op == 0x80 || op == 0x81 || op == 0x82)
            {
                Print(" -> ");
                Hex8(U32At(at));
                at = at + 4;
            }
        }
        EndLine();
    }
}
