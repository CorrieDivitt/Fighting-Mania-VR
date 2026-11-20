// Applies Fighting Mania (GQ918 EAA) labels found by static analysis on 2026-11-19.
// Target: GQ918_EAA_main.exe (SHA1 2ac7ba69d1a5a31d63c41aa2a31edb1a583dc8a5), loaded at 0x80010000.
// Run from Script Manager after auto-analysis. Safe to re-run.
// Names ending in _q are inferred from behaviour, not confirmed by a trace.
//@category FightingMania

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;

public class FM_ApplyLabels extends GhidraScript {

    private void fn(long addr, String name, String comment) throws Exception {
        Address a = toAddr(addr);
        Function f = getFunctionAt(a);
        if (f == null) {
            disassemble(a);
            f = createFunction(a, name);
        }
        if (f != null) {
            f.setName(name, SourceType.USER_DEFINED);
            if (comment != null) f.setComment(comment);
        } else {
            println("could not create function at " + a);
        }
    }

    private void lbl(long addr, String name, String comment) throws Exception {
        Address a = toAddr(addr);
        createLabel(a, name, true, SourceType.USER_DEFINED);
        if (comment != null) setPlateComment(a, comment);
    }

    @Override
    public void run() throws Exception {
        // ---- boot / main
        fn(0x8002cdb8L, "main_init_and_loop", "Init steps (7-seg progress codes via seg7_write_hex), then frame loop: VSync, watchdog, ADC poll, pad update, game step, lamps.");
        fn(0x80031b38L, "boot_step_dispatch", "Calls step table at 0x8013C22C indexed by state.");
        fn(0x80032748L, "boot_read_flash_header", "Flash ID on device 0 bank 0, then copies 16 header bytes.");
        fn(0x800327b0L, "boot_flash_checksum", "'CHECKING... %3d%%' at boot. Sums every bank of the 5 regions in g_flashsum_regions (onboard banks 0-3, PC card banks 0-7). This is the boot sweep that writes 0x50-0x57 to the bank register. Returns -1 if all regions pass, else an error code from 0x8013C260 (8 = PC card). Non-negative result -> fatal_error_screen.");
        fn(0x80112114L, "fatal_error_screen", "Draws an error and loops forever.");
        fn(0x80112088L, "fatal_error_flash", null);

        // ---- flash / PC card bank switching (0x1f500000)
        fn(0x8010c5d8L, "bank_set_page", "control reg bits 0-3 = page (4 MB window at 0x1f000000). Shadow in g_bank_reg_shadow.");
        fn(0x8010c60cL, "bank_set_page_cs", null);
        fn(0x8010c660L, "bank_set_device", "control reg bits 4-5 = device: 0 onboard flash, 1 PC card slot 1, 2 PC card slot 2.");
        fn(0x8010c698L, "bank_set_device_cs", null);
        fn(0x8010c6f0L, "cart_sda_dir", "control reg bit 6 (security cartridge SDA direction).");
        fn(0x8010c71cL, "cart_sda_dir_cs", null);
        fn(0x801191ccL, "flash_read_id", "a0=device a1=page. AMD autoselect at 0xAAA/0x554. Returns 1 Intel 0x89/0xAA, 2 Fujitsu 0x04/0xAD or 0x3D, 3 0x04/0xA4, else 0.");
        fn(0x80119190L, "pccard_detect_mask", "~IN1 (0x1f400006) bits 10-11 -> slot1/slot2 present.");
        fn(0x80119b4cL, "find_boot_device", "Tries device 2, 1, 0: flash ID + 'PS-X EXE' at 0x24 + CRC32. Returns first passing device or -1.");
        fn(0x80119bdcL, "check_flash_exe_header_crc", null);

        // ---- flash checksum (boot + FLASH ROM CHECK menu)
        fn(0x801098b4L, "flashsum_init", null);
        fn(0x80109934L, "flashsum_step", null);
        fn(0x80109a50L, "flashsum_region_begin", null);
        fn(0x80109abcL, "flashsum_chunk", null);
        fn(0x80109b84L, "flashsum_bank_begin", "flash_read_id(device, page) then 32 x 128 KB sectors.");
        fn(0x80109cbcL, "flashsum_read_stored", "Stored sums read from the last bytes of onboard page 3 (0x1f3fffe0-0x1f3fffff).");
        fn(0x80109d9cL, "flashsum_region_verify", "Two 16-bit sums per region; sum + stored == 0xFFFF passes.");

        // ---- file system on the boot device
        fn(0x80108bd8L, "fs_reset", null);
        fn(0x80108da0L, "fs_set_device", null);
        fn(0x80108c10L, "fs_mount", "Directory at page 1 offset 0x1000; 0x10C-byte entries; chained via +0xF02/+0xF04.");
        fn(0x80108ea4L, "fs_find", "Binary search by name.");
        fn(0x80108dacL, "fs_load", null);
        fn(0x80109190L, "fs_read", null);
        fn(0x801092d0L, "fs_read_file", null);

        // ---- inputs, ADC (pads), outputs
        fn(0x8010c51cL, "io_read_inputs", "Reads IN0-IN3 (0x1f400004-0x1f40000e), inverts, packs 3 halfwords.");
        fn(0x8002f0d0L, "pad_adc_poll", "Per frame. DIP2 off: reads ADC0838 channels via adc0838_read_channel, stores 255-value at g_adc_values. DIP2 on: pad_sim_position_q.");
        fn(0x8002f218L, "adc0838_read_channel", "Bit-bangs the cartridge ADC0838 via 0x1f6a0000 (d0 CS, d1 CLK, d5 DI); DO read from IN1 bit 8.");
        fn(0x8002f61cL, "pad_sim_position_q", "Returns word from 0x801DAD58[ch]; likely the game's built-in I/O simulation.");
        fn(0x8002f648L, "pad_init", "Fills g_pads from g_pad_hw_table; sets motor duty 3.");
        fn(0x8002f700L, "pad_update_and_motor_pwm", "Per-pad state machine (modes FREE/UP/DOWN/U&D/CALI), then writes motor bytes to 0x1f640090/0x1f640098 with a 4-step software PWM.");
        fn(0x8002f99cL, "pad_set_motor_duty", "0-3");
        fn(0x8002fa04L, "pad_set_mode", "a0=pad a1=mode");
        fn(0x8002fa40L, "pads_set_mode_all_cali_q", "pad_set_mode(i,4) for all six pads");
        fn(0x8002fab8L, "motors_all_off", null);
        fn(0x8002effcL, "lamps_write", "Builds I/O board output byte 1 from g_lamp_flags and writes 0x1f640088.");
        fn(0x8006b2e4L, "dotmatrix_write", "Bit-bangs 16 x 64 bytes to 0x1f600000 ('DOTMAT').");
        fn(0x8010c1e8L, "seg7_write_raw", "0x1f640010: I/O board 7-segment digits.");
        fn(0x8010c1f8L, "seg7_write_hex", "Byte -> two digits via g_seg7_font.");
        fn(0x8010c5c8L, "watchdog_kick", "0x1f5c0000");

        // ---- sound
        fn(0x8006c790L, "sound_init", "Sets g_sound_enabled = 1. Boot step 4.");
        fn(0x8006c838L, "sound_shutdown", null);
        fn(0x8006dd80L, "sound_tick", "Runs only while g_sound_enabled.");
        fn(0x8006cbf0L, "bgm_state_machine", "State in g_bgm_state.");
        fn(0x8006e024L, "bgm_request", null);
        fn(0x8006df88L, "bgm_load_and_play", "a0=-1 skips.");
        fn(0x8006bac8L, "card_read_clip", "Reads from device g_sound_card_device using g_sound_clip_offsets; crosses 4 MB pages.");
        fn(0x8006bd18L, "card_stream_read", null);
        fn(0x8006bfa0L, "card_read_clip2_q", null);

        // ---- globals
        lbl(0x8038AE3AL, "g_bank_reg_shadow", "u16 copy of 0x1f500000");
        lbl(0x803791E0L, "g_fs_device", null);
        lbl(0x801DAD80L, "g_pads", "6 x 0x60. Order LT, LM, LB, RT, RM, RB. +0x00 mode, +0x10 ADC channel, +0x30 motor port index, +0x34 motor+ bit, +0x36 motor- bit");
        lbl(0x801DAAD8L, "g_adc_values", "byte pairs per channel: current, previous");
        lbl(0x801DAB98L, "g_lamp_flags", "6 words LT..RB, then +0x30 Start, +0x34 Select");
        lbl(0x8013C0E0L, "g_pad_hw_table", "6 x 16 bytes, copied into g_pads");
        lbl(0x8013C140L, "g_motor_ports", "{ptr 0x1f640090, u16 value, u16 shadow} x2");
        lbl(0x8013C158L, "g_motor_pwm_counter", null);
        lbl(0x8013C15CL, "g_motor_pwm_duty", null);
        lbl(0x80143574L, "g_output_port_names", "LAMP 0x1f640088, DOTMAT 0x1f600000, MOTOR0 0x1f640090, MOTOR1 0x1f640098");
        lbl(0x801435A4L, "g_outputs_inhibit_q", "nonzero skips lamps, motors and dot matrix");
        lbl(0x8015B114L, "g_flashsum_regions", "{device, first page, page count, flag} x5");
        lbl(0x8016DB68L, "g_seg7_font", null);
        lbl(0x8034E278L, "g_sound_enabled", null);
        lbl(0x80144FFFL, "g_bgm_state", null);
        lbl(0x80016A64L, "g_sound_card_device", "u16, initial value 1 (PC card slot 1)");
        lbl(0x80145180L, "g_sound_clip_offsets", null);
        // ---- pad modes and judging (added 2026-11-19, second pass)
        fn(0x8002fc18L, "padmode0_free", null);
        fn(0x8002fdfcL, "padmode1_up", "Drive out, hold 60 frames, idle.");
        fn(0x8002feb4L, "padmode2_down", "Drive in, hold 60 frames, idle.");
        fn(0x8002ff6cL, "padmode3_attack", "Gameplay swing. Steps: 0 drive out; 1 rising (phase=norm, hit if raw drop >10); 2 extended, lamp window (phase=256 for g_hold_frames, hit if drop >15 or norm<166); 3 retracting (phase=512-norm, hit if drop >10); 10-12 hit -> retract.");
        fn(0x8002fc30L, "padmode4_calibrate", "Out 180 frames -> ext; in 60 frames -> ret; ext -= (ext-ret)/10; hi = ret+90%, lo = ret+10%.");
        fn(0x800302f4L, "padmode5_attack_no_retract_q", null);
        fn(0x80030518L, "padmode6_up_wait_q", null);
        fn(0x8002fb88L, "padmode8_q", null);
        fn(0x8002fbecL, "padmode9_q", null);
        fn(0x8002fb54L, "pad_try_drive_out", "Sets motor cmd 1 once the 13-frame reverse lockout has expired; returns 1 when driving.");
        fn(0x8002fbb4L, "pad_try_drive_in", null);
        fn(0x80030684L, "pad_motor_bits_update", "cmd 0 off, 1 out (+bit), 2 in (-bit), 3 both.");
        fn(0x80038288L, "pad_attack_driver", "Per fight per pad: launches an attack when the fight control block requests it (mode from ctrl+0x70[pad]), then judges the result.");
        fn(0x8003846cL, "judge_hit", "Looks up the hit phase in a judgement table: entries {phase_from, result, flags, x}. Result 1 counter (flags&2), 2 block, 3 late block, 4 early, 5 miss.");
        fn(0x80038e80L, "set_hold_time_for_stage", "g_hold_frames = g_hold_frames_table[stage][level].");
        lbl(0x8013C160L, "g_hold_frames", "frames a pad stays fully out and lit; default 60");
        lbl(0x8013C0D8L, "g_motor_reverse_lockout", "13 frames each direction");
        lbl(0x8013F848L, "g_hold_frames_table", "12 stages x 8 levels, s16 frames (40 down to 5)");
        lbl(0x8013F4A0L, "g_judge_tables_normal", null);
        lbl(0x8013F840L, "g_judge_tables_mode2", null);
        lbl(0x8013F31CL, "judge_table_wide", "counter 252-259");
        lbl(0x8013F364L, "judge_table_mid", "counter 253-258");
        lbl(0x8013F3ACL, "judge_table_narrow", "counter 254-257");
        lbl(0x801DAFC0L, "g_pad_results", "6 x 12 bytes: state (1 rising, 2 out, 3 retracting), phase 0-512, phase at hit (-1 none)");
        fn(0x8006c3a8L, "sound_spu_irq_setup", "Uploads a 128-byte silent loop to SPU 0x1700, sets SPU IRQ address 0x1738, registers spu_irq_callback.");
        fn(0x8006c450L, "spu_irq_callback", "Runs sound_tick on every SPU IRQ; this is the music engine's clock.");
        fn(0x8013a584L, "SpuSetIRQCallback", null);
        fn(0x8013a544L, "SpuSetIRQAddr", null);
        fn(0x8013a404L, "SpuSetIRQ", null);
        fn(0x8006c364L, "spu_kick", "Every frame from the vblank callback: keys on voice 7 and re-arms the SPU IRQ (SpuSetIRQ reset).");
        fn(0x8002cf04L, "vblank_callback_q", "Per-frame interrupt work: frame counter, SPU kick, other per-frame I/O.");
        fn(0x8013a934L, "SpuIsTransferCompleted", "BIOS TestEvent on the SPU DMA event; music start waits on it.");
        fn(0x8013b6b4L, "SpuGetVoiceAttr", "Reads voice current volume at 0x1F801E00+; unmapped in MAME.");
        println("Fighting Mania labels applied.");
    }
}
