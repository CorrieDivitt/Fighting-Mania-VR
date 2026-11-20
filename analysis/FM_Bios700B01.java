// FM_Bios700B01.java - Fighting Mania VR: set up the Konami 700B01 System 573 BIOS
// in Ghidra and export its function list for psxrecomp573's bios/700B01.toml.
//
// Run on a Raw Binary import of 700b01.22g (MIPS:LE:32:default, base 0xBFC00000),
// after auto-analysis. Safe to run more than once.
//
// What it does:
//  1. Adds RAM blocks holding the code the BIOS copies or loads out of the ROM:
//       kernel ramtext   ROM 0xBFC10000 + 0x9000  -> RAM 0x00000500
//       GX700 CHECK EXE  ROM 0xBFC28800 + 0x10000 -> RAM 0x80010000
//       boot shell EXE   ROM 0xBFC60800 + 0x18000 -> RAM 0x80380000
//  2. Disassembles and labels the known entry points.
//  3. Re-runs analysis on the new blocks.
//  4. Writes every function to F:/FightingMania/work/analysis/700b01_functions.tsv
//     (block, address, ROM source address, name, size) and the memory map to
//     700b01_blocks.tsv.
//@category FightingMania

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.PrintWriter;

public class FM_Bios700B01 extends GhidraScript {

    private static final String OUT_DIR = "F:/FightingMania/work/analysis";

    // name, ROM source, RAM destination, length
    private static final Object[][] BLOCKS = {
        {"kernel_ram", 0xBFC10000L, 0x00000500L, 0x9000L},
        {"gx700_check", 0xBFC28800L, 0x80010000L, 0x10000L},
        {"boot_shell", 0xBFC60800L, 0x80380000L, 0x18000L},
    };

    // address, label
    private static final Object[][] LABELS = {
        {0xBFC00000L, "reset"},
        {0xBFC00188L, "bus_setup_table_apply"},
        {0xBFC003F0L, "kernel_copy_second_half"},
        {0xBFC004C0L, "kernel_copy"},
        {0xBFC04FC4L, "program_rom_check_license"},
        {0xBFC050C8L, "program_rom_call"},
        {0xBFC05504L, "kernel_main_rom"},
        {0xBFC160E0L, "Krom2RawAdd"},
        {0xBFC18000L, "post_ram_test"},
        {0xBFC202A4L, "program_rom_entry"},
        {0xBFC20144L, "program_rom_main"},
        {0x00000500L, "kernel_ram_entry"},
        {0x80012C64L, "gx700_check_start"},
        {0x803847C0L, "boot_shell_start"},
        {0x803826ECL, "shell_flash_check"},
        {0x80382A28L, "shell_flash_load"},
        {0x803828CCL, "shell_cd_check"},
        {0x8038D9ACL, "shell_flash_select_device"},
        {0x8038D920L, "shell_flash_select_page"},
    };

    @Override
    protected void run() throws Exception {
        Memory mem = currentProgram.getMemory();

        for (Object[] b : BLOCKS) {
            String name = (String) b[0];
            Address src = toAddr((Long) b[1]);
            Address dst = toAddr((Long) b[2]);
            int len = (int) (long) (Long) b[3];
            if (mem.getBlock(name) != null) {
                println("block " + name + " already present");
                continue;
            }
            byte[] bytes = new byte[len];
            int got = mem.getBytes(src, bytes);
            if (got != len) {
                throw new Exception("short read for " + name + ": " + got);
            }
            MemoryBlock blk = mem.createInitializedBlock(name, dst,
                    new ByteArrayInputStream(bytes), len, monitor, false);
            blk.setRead(true);
            blk.setWrite(true);
            blk.setExecute(true);
            blk.setComment("copied from ROM " + src);
            println("added " + name + " at " + dst + " (" + len + " bytes from " + src + ")");
        }

        for (Object[] l : LABELS) {
            Address a = toAddr((Long) l[0]);
            String label = (String) l[1];
            if (mem.getBlock(a) == null) {
                println("no memory at " + a + " for " + label);
                continue;
            }
            disassemble(a);
            Function f = getFunctionAt(a);
            if (f == null) {
                f = createFunction(a, label);
            }
            if (f != null) {
                f.setName(label, SourceType.USER_DEFINED);
            } else {
                createLabel(a, label, true);
            }
        }

        analyzeChanges(currentProgram);

        new File(OUT_DIR).mkdirs();
        try (PrintWriter w = new PrintWriter(new File(OUT_DIR, "700b01_blocks.tsv"), "UTF-8")) {
            w.println("name\tstart\tend\tcomment");
            for (MemoryBlock blk : mem.getBlocks()) {
                w.println(blk.getName() + "\t" + blk.getStart() + "\t" + blk.getEnd() + "\t"
                        + (blk.getComment() == null ? "" : blk.getComment()));
            }
        }

        int count = 0;
        try (PrintWriter w = new PrintWriter(new File(OUT_DIR, "700b01_functions.tsv"), "UTF-8")) {
            w.println("block\taddress\trom_source\tname\tsize");
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext()) {
                Function f = it.next();
                Address a = f.getEntryPoint();
                MemoryBlock blk = mem.getBlock(a);
                String bname = blk == null ? "?" : blk.getName();
                long rom = a.getOffset();
                for (Object[] b : BLOCKS) {
                    long dst = (Long) b[2];
                    long len = (Long) b[3];
                    if (bname.equals(b[0]) && rom >= dst && rom < dst + len) {
                        rom = (Long) b[1] + (rom - dst);
                    }
                }
                w.printf("%s\t0x%08X\t0x%08X\t%s\t%d%n", bname, a.getOffset(), rom,
                        f.getName(), f.getBody().getNumAddresses());
                count++;
            }
        }
        println("wrote " + count + " functions to " + OUT_DIR + "/700b01_functions.tsv");
    }
}
