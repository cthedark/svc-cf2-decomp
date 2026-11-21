// Pre-analysis step for the Card Fighters 2 Ghidra project (run with -preScript).
//
// Checks that the memory map made by the Neo Geo Pocket loader matches what this project
// expects, creates any missing block as uninitialized, and names the main RAM regions.
// It never reads or writes BIOS bytes: the BIOS block stays uninitialized.
//
// @category NGPC
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;

public class NgpcPrepare extends GhidraScript {

	// name, start, length, write, execute, volatile
	private static final Object[][] BLOCKS = {
		{ "IO_INTERNAL",   0x000000L, 0x000100L, true,  false, true  },
		{ "RAM_RESERVED",  0x000100L, 0x003F00L, true,  false, true  },
		{ "CPU_RAM",       0x004000L, 0x002C00L, true,  false, false },
		{ "CPU_WORKSPACE", 0x006C00L, 0x000400L, true,  false, false },
		{ "APU_RAM",       0x007000L, 0x001000L, true,  false, false },
		{ "VIDEO_RAM",     0x008000L, 0x004000L, true,  false, false },
		{ "ROM_CART",      0x200000L, 0x200000L, true,  true,  false },
		{ "ROM_BIOS",      0xFF0000L, 0x010000L, false, true,  false },
	};

	@Override
	public void run() throws Exception {
		Memory mem = currentProgram.getMemory();
		for (Object[] b : BLOCKS) {
			String name = (String) b[0];
			Address start = toAddr((Long) b[1]);
			long len = (Long) b[2];
			MemoryBlock blk = mem.getBlock(start);
			if (blk == null) {
				blk = mem.createUninitializedBlock(name, start, len, false);
				blk.setRead(true);
				blk.setWrite((Boolean) b[3]);
				blk.setExecute((Boolean) b[4]);
				blk.setVolatile((Boolean) b[5]);
				println("created missing block " + name + " at " + start);
			}
			else if (!blk.getStart().equals(start) || blk.getSize() != len) {
				printerr(String.format("block at %s is %s %s-%s, expected %s len 0x%x", start, blk.getName(),
					blk.getStart(), blk.getEnd(), name, len));
			}
		}
		MemoryBlock bios = mem.getBlock(toAddr(0xFF0000L));
		if (bios.isInitialized()) {
			printerr("ROM_BIOS is initialized; this project expects no BIOS image to be loaded");
		}

		// Ghidra's address-table guesser treats the game's string pointer table
		// (0x2E0000-0x2E61A7) as a code table and disassembles ~40 KB of text as code.
		// NgpcSeed.java runs it again over the code area only, and reads the pointer tables
		// that instructions index. See docs/notes-disassembly.md.
		setAnalysisOption(currentProgram, "Create Address Tables", "false");
		// The no-return guesser marked 4 routines that end in `ret` (0x207a09, 0x206842, ...)
		// as non-returning and cut the flow after ~700 calls to them.
		setAnalysisOption(currentProgram, "Non-Returning Functions - Discovered", "false");

		// Region labels used by later scripts and notes.
		label(0x7000L, "Z80_SHARED_RAM");
		label(0x6FB8L, "INT_VECTOR_TABLE");
		label(0xFFFE00L, "BIOS_JUMP_TABLE");

		for (MemoryBlock blk : mem.getBlocks()) {
			println(String.format("block %-14s %s-%s init=%s w=%s x=%s vol=%s", blk.getName(), blk.getStart(),
				blk.getEnd(), blk.isInitialized(), blk.isWrite(), blk.isExecute(), blk.isVolatile()));
		}
	}

	private void label(long addr, String name) throws Exception {
		currentProgram.getSymbolTable().createLabel(toAddr(addr), name, SourceType.USER_DEFINED);
	}
}
