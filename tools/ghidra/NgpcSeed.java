// Post-analysis seeding for the Card Fighters 2 Ghidra project (run with -postScript,
// before NgpcExport.java).
//
// 1. Interrupt handlers. NGPC games write their own handler pointers into the RAM vector
//    table at 0x6FB8-0x6FFF. Finds (a) direct stores `ld (0x6Fxx),reg` whose register was
//    loaded from an immediate a few instructions earlier, and (b) block copies whose
//    destination register is loaded with 0x6FB8 (the source table is read from the ROM
//    at the address the caller passes). Each handler becomes a function named int_<slot>.
// 2. Code pointers. ROM-address immediates that are stored to memory, called through a
//    register, or (when inside the code area) passed in a register to a direct call
//    (task continuations, task creation, callbacks). A target that decodes as a valid
//    subroutine and is not yet code is disassembled and made a function (cont_<addr>).
//    Targets already inside a function are only listed (they are continuation entry
//    points inside a function body).
//    The task-continuation idiom `lda XIX,<code>; ld (XIZ),XIX` (bytes F2 xx xx xx 34 B6 64)
//    is also found by a byte scan of the ROM, since most of those chains have no flow in.
//    Pointer tables behind unresolved `call/jp Xr` (`ld Xr,<table>` ... `ld Xr,(Xr+idx)`) are
//    read entry by entry; call-table targets become functions (tbl_<addr>).
// 3. BIOS calls. Finds the game's BIOS wrapper (a function that loads 0xFFFE00, the BIOS
//    jump table) and every `swi 1`, then backtracks from each call site for the constant
//    put in RW3 (the call number). Writes config/bios_calls.txt.
// 4. Repeats 1-2 with re-analysis until nothing new is found (at most 20 rounds), runs
//    Ghidra's address-table analyzer over the code area only, then repeats 1-2 again.
// 5. Lists instructions that reference the string pointer table at 0x2E0FBC.
//
// Output with instruction text goes to work/ghidra/out/ only. config/ gets addresses only.
//
// @category NGPC
import java.io.File;
import java.io.PrintWriter;
import java.util.*;

import ghidra.app.script.GhidraScript;
import ghidra.app.util.PseudoDisassembler;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.*;

public class NgpcSeed extends GhidraScript {

	static final String[] SLOTS = { "swi3", "swi4", "swi5", "swi6", "rtc_alarm", "vblank", "z80", "timer0",
		"timer1", "timer2", "timer3", "serial_tx", "serial_rx", "reserved_6fec", "dma0_end", "dma1_end",
		"dma2_end", "dma3_end" };

	static final String[] BIOS = { "SHUTDOWN", "CLOCKGEARSET", "RTCGET", "UNK_03", "INTLVSET", "SYSFONTSET",
		"FLASHWRITE", "FLASHALLERS", "FLASHERS", "ALARMSET", "UNK_0a", "ALARMDOWNSET", "UNK_0c",
		"FLASHPROTECT", "GETMODESET", "UNK_0f", "COMINIT", "COMSENDSTART", "COMRECEIVESTART",
		"COMCREATEDATA", "COMGETDATA", "COMONRTS", "COMOFFRTS", "COMSENDSTATUS", "COMRECEIVESTATUS",
		"COMCREATEBUFDATA", "COMGETBUFDATA" };

	static final long ROM_LO = 0x200000L, ROM_HI = 0x400000L;

	File projRoot, outDir, cfgDir;
	Listing listing;
	FunctionManager fm;
	Memory mem;

	// slot address -> handler -> set of write sites
	TreeMap<Long, TreeMap<Long, TreeSet<String>>> vectors = new TreeMap<>();
	// target -> kind/site description
	TreeMap<Long, TreeSet<String>> codePtrs = new TreeMap<>();
	TreeSet<Long> rejected = new TreeSet<>();
	TreeSet<Long> createdFns = new TreeSet<>();

	@Override
	public void run() throws Exception {
		String root = System.getenv("CF2_PROJECT_ROOT");
		if (root == null) {
			throw new IllegalStateException("set CF2_PROJECT_ROOT (tools/ghidra/run_analysis.sh does this)");
		}
		projRoot = new File(root);
		outDir = new File(projRoot, "work/ghidra/out");
		cfgDir = new File(projRoot, "config");
		outDir.mkdirs();
		cfgDir.mkdirs();
		listing = currentProgram.getListing();
		fm = currentProgram.getFunctionManager();
		mem = currentProgram.getMemory();

		PrintWriter log = new PrintWriter(new File(outDir, "seed-log.txt"));
		log.println("functions before seeding: " + fm.getFunctionCount());

		seedRounds(log, "pass 1");

		// Address-table guessing, limited to the code area. NgpcPrepare turns the analyzer off
		// for the whole ROM because the text pointer tables at 0x2E0000+ make it disassemble
		// text as code. The code area is 0x200000 up to the end of the last 64 KiB block
		// holding code (after pass 1) before the first 64 KiB block with none.
		long codeEnd = codeAreaEnd();
		log.println(String.format("code area for address tables: %06x-%06x", ROM_LO, codeEnd - 1));
		if (codeEnd > ROM_LO) {
			// The manager's instance has the program's analysis options loaded; a fresh
			// instance has zeroed options and throws.
			ghidra.app.services.Analyzer at = ghidra.app.plugin.core.analysis.AutoAnalysisManager
				.getAnalysisManager(currentProgram).getAnalyzer("Create Address Tables");
			ghidra.app.util.importer.MessageLog ml = new ghidra.app.util.importer.MessageLog();
			at.added(currentProgram,
				new ghidra.program.model.address.AddressSet(toAddr(ROM_LO), toAddr(codeEnd - 1)), monitor, ml);
			if (ml.hasMessages()) log.println("address tables: " + ml);
			analyzeChanges(currentProgram);
		}
		log.println("functions after code-area address tables: " + fm.getFunctionCount());
		seedRounds(log, "pass 2");
		log.close();

		writeVectors();
		writeCodePointers();
		writeBiosCalls();
		writeTextTableRefs();
	}

	void seedRounds(PrintWriter log, String pass) throws Exception {
		for (int round = 1; round <= 20; round++) {
			int before = createdFns.size() + vectorHandlerCount();
			findVectorWrites();
			int made = seedHandlers(log) + seedCodePointers(log) + seedPointerTables(log);
			analyzeChanges(currentProgram);
			log.println(String.format("%s round %d: new functions %d, total functions %d", pass, round, made,
				fm.getFunctionCount()));
			if (made == 0 && createdFns.size() + vectorHandlerCount() == before) {
				break;
			}
		}
	}

	int vectorHandlerCount() {
		int n = 0;
		for (var m : vectors.values()) n += m.size();
		return n;
	}

	// ---------- helpers ----------

	/** Immediate loaded into `reg` within `depth` instructions before `ins`, in straight-line code. */
	Long immBefore(Instruction ins, String reg, int depth) {
		Instruction p = ins.getPrevious();
		for (int i = 0; i < depth && p != null; i++, p = p.getPrevious()) {
			if (p.getFlowType().isJump() || p.getFlowType().isTerminal()) return null;
			if (p.getNumOperands() == 2 && p.getDefaultOperandRepresentation(0).equals(reg)
				&& !p.toString().startsWith("ld (")) {
				String m = p.getMnemonicString().toLowerCase();
				Object[] o = p.getOpObjects(1);
				if ((m.equals("ld") || m.equals("lda")) && o.length == 1 && o[0] instanceof Scalar) {
					return ((Scalar) o[0]).getUnsignedValue();
				}
				return null; // reg overwritten by something else
			}
		}
		return null;
	}

	long readDword(long addr) throws Exception {
		return mem.getInt(toAddr(addr)) & 0xFFFFFFFFL;
	}

	boolean inRom(long v) {
		return v >= ROM_LO && v < ROM_HI;
	}

	void addVector(long slot, long handler, String site) {
		vectors.computeIfAbsent(slot, k -> new TreeMap<>()).computeIfAbsent(handler, k -> new TreeSet<>()).add(site);
	}

	// ---------- 1. vector table ----------

	void findVectorWrites() throws Exception {
		ReferenceManager rm = currentProgram.getReferenceManager();
		for (long a = 0x6FB8L; a < 0x7000L; a += 4) {
			for (Reference r : rm.getReferencesTo(toAddr(a))) {
				if (!r.getReferenceType().isWrite()) continue;
				Instruction ins = listing.getInstructionAt(r.getFromAddress());
				if (ins == null || ins.getNumOperands() != 2) continue;
				String src = ins.getDefaultOperandRepresentation(1);
				Long v = immBefore(ins, src, 4);
				if (v != null && inRom(v)) addVector(a, v, "direct@" + ins.getAddress());
			}
		}
		// Block copies: a function that loads 0x6FB8 into a register and copies from XIX.
		InstructionIterator it = listing.getInstructions(true);
		while (it.hasNext()) {
			Instruction ins = it.next();
			Object[] o = ins.getNumOperands() == 2 ? ins.getOpObjects(1) : new Object[0];
			if (o.length != 1 || !(o[0] instanceof Scalar) || ((Scalar) o[0]).getUnsignedValue() != 0x6FB8L) continue;
			if (!ins.getDefaultOperandRepresentation(0).equals("XIY")) continue;
			Function f = fm.getFunctionContaining(ins.getAddress());
			if (f == null) continue;
			Instruction n = ins.getNext();
			long count = 18;
			if (n != null && n.getMnemonicString().equalsIgnoreCase("ld") && n.getDefaultOperandRepresentation(0).equals("B")
				&& n.getOpObjects(1).length == 1 && n.getOpObjects(1)[0] instanceof Scalar) {
				count = ((Scalar) n.getOpObjects(1)[0]).getUnsignedValue();
			}
			for (Reference cr : rm.getReferencesTo(f.getEntryPoint())) {
				if (!cr.getReferenceType().isCall()) continue;
				Instruction call = listing.getInstructionAt(cr.getFromAddress());
				if (call == null) continue;
				Long table = immBefore(call, "XIX", 4);
				if (table == null || !inRom(table)) continue;
				for (int i = 0; i < count && 0x6FB8L + 4 * i < 0x7000L; i++) {
					long h = readDword(table + 4L * i);
					if (inRom(h)) {
						addVector(0x6FB8L + 4 * i, h, String.format("table@%06x(slot %d) via %s", table, i, call.getAddress()));
					}
				}
			}
		}
	}

	int seedHandlers(PrintWriter log) throws Exception {
		int made = 0;
		for (var e : vectors.entrySet()) {
			String slot = SLOTS[(int) ((e.getKey() - 0x6FB8L) / 4)];
			for (long h : e.getValue().keySet()) {
				Address a = toAddr(h);
				String name = String.format("int_%s_%06x", slot, h);
				if (fm.getFunctionAt(a) == null) {
					if (listing.getInstructionAt(a) == null) disassemble(a);
					Function f = createFunction(a, name);
					if (f != null) { made++; createdFns.add(h); }
					else log.println("could not create handler function at " + a);
				}
				else {
					// A handler shared by several slots keeps the first slot's name.
					Function f = fm.getFunctionAt(a);
					if (f.getSymbol().getSource() == SourceType.DEFAULT || f.getName().startsWith("cont_")) {
						f.setName(name, SourceType.ANALYSIS);
					}
				}
			}
		}
		return made;
	}

	// ---------- 2. code pointers ----------

	/**
	 * Pointer tables behind unresolved computed branches:
	 *   ld/lda Xr,<table> ... ld Xr,(Xr+idx) ... call/jp Xr
	 * Reads 32-bit entries from the table while each is a ROM address that is already an
	 * instruction or decodes as a valid subroutine (max 256). Adds the flow references and
	 * makes call targets functions.
	 */
	int seedPointerTables(PrintWriter log) throws Exception {
		PseudoDisassembler pd = new PseudoDisassembler(currentProgram);
		ReferenceManager rm = currentProgram.getReferenceManager();
		List<Instruction> branches = new ArrayList<>();
		InstructionIterator it = listing.getInstructions(true);
		while (it.hasNext()) {
			Instruction ins = it.next();
			if (!ins.getFlowType().isComputed() || ins.getMnemonicString().equals("swi")) continue;
			boolean resolved = false;
			for (Reference r : ins.getReferencesFrom()) if (r.getReferenceType().isFlow()) resolved = true;
			if (!resolved) branches.add(ins);
		}
		int made = 0;
		for (Instruction br : branches) {
			int op = br.getNumOperands() - 1;
			String reg = br.getDefaultOperandRepresentation(op);
			if (!reg.startsWith("X") || br.toString().contains("(")) continue;
			// find `ld reg,(reg+idx)` then the immediate loaded into reg before it
			Instruction p = br.getPrevious();
			Instruction load = null;
			for (int i = 0; i < 8 && p != null; i++, p = p.getPrevious()) {
				if (p.getFlowType().isJump() || p.getFlowType().isTerminal()) break;
				String t = p.toString();
				if (t.startsWith("ld " + reg + ",(" + reg + "+") && !t.matches(".*\\+0x[0-9a-f]+\\)$")) { load = p; break; }
			}
			if (load == null) continue;
			Long base = immBefore(load, reg, 10);
			if (base == null || !inRom(base)) continue;
			boolean isCall = br.getFlowType().isCall();
			int n = 0;
			for (; n < 256; n++) {
				long ea = base + 4L * n;
				if (n > 0 && (rm.hasReferencesTo(toAddr(ea)) || listing.getInstructionContaining(toAddr(ea)) != null)) break;
				long v = readDword(ea);
				if (!inRom(v) || (v >= base && v < base + 4L * (n + 1))) break;
				Address a = toAddr(v);
				boolean ok = listing.getInstructionAt(a) != null
					|| (listing.getInstructionContaining(a) == null && listing.getDefinedDataContaining(a) == null
						&& pd.checkValidSubroutine(a, true, true, false));
				if (!ok) break;
				codePtrs.computeIfAbsent(v, k -> new TreeSet<>())
					.add(String.format("table@%06x[%d]via%06x", base, n, br.getAddress().getOffset()));
				rm.addMemoryReference(br.getAddress(), a, isCall ? RefType.COMPUTED_CALL : RefType.COMPUTED_JUMP,
					SourceType.ANALYSIS, op);
				if (listing.getInstructionAt(a) == null) disassemble(a);
				if (isCall && fm.getFunctionAt(a) == null && fm.getFunctionContaining(a) == null) {
					if (createFunction(a, String.format("tbl_%06x", v)) != null) { made++; createdFns.add(v); }
				}
			}
			log.println(String.format("table %06x for %s %s: %d entries", base, br.getAddress(), br, n));
		}
		return made;
	}

	/**
	 * End of the code area: the first 64 KiB block of ROM with under 1 KiB of instructions
	 * (a few stray instructions from mis-followed flows do not extend it).
	 */
	long codeAreaEnd() {
		long end = ROM_LO;
		while (end < ROM_HI) {
			long bytes = 0;
			InstructionIterator ii = listing.getInstructions(
				new ghidra.program.model.address.AddressSet(toAddr(end), toAddr(end + 0xFFFFL)), true);
			while (ii.hasNext() && bytes < 1024) bytes += ii.next().getLength();
			if (bytes < 1024) break;
			end += 0x10000L;
		}
		return end;
	}

	long codeHi = ROM_LO;

	boolean idiomsDone = false;

	/**
	 * The task system's continuation idiom, `lda XIX,<code>` + `ld (XIZ),XIX`, encoded as
	 * F2 aa bb cc 34 B6 64. A task stores where it resumes into its slot and returns; the
	 * scheduler later calls (XIZ). Most of these chains are reached only through other
	 * continuations, so flow analysis misses them. Scanning the bytes finds every link: both
	 * the site (an instruction start) and the target are disassembled; a target that is a
	 * valid subroutine becomes a function.
	 */
	int seedIdioms(PrintWriter log) throws Exception {
		if (idiomsDone) return 0;
		idiomsDone = true;
		byte[] rom = new byte[(int) (ROM_HI - ROM_LO)];
		mem.getBytes(toAddr(ROM_LO), rom);
		PseudoDisassembler pd = new PseudoDisassembler(currentProgram);
		int sites = 0, made = 0, bad = 0;
		for (int i = 0; i + 7 <= rom.length; i++) {
			if ((rom[i] & 0xFF) != 0xF2 || (rom[i + 4] & 0xFF) != 0x34 || (rom[i + 5] & 0xFF) != 0xB6
				|| (rom[i + 6] & 0xFF) != 0x64) continue;
			long v = (rom[i + 1] & 0xFFL) | (rom[i + 2] & 0xFFL) << 8 | (rom[i + 3] & 0xFFL) << 16;
			if (!inRom(v)) continue;
			sites++;
			Address site = toAddr(ROM_LO + i), a = toAddr(v);
			codePtrs.computeIfAbsent(v, k -> new TreeSet<>()).add("idiom@" + site);
			if (listing.getInstructionContaining(site) == null) disassemble(site);
			if (fm.getFunctionContaining(a) != null || listing.getInstructionAt(a) != null) continue;
			if (listing.getInstructionContaining(a) != null || !pd.checkValidSubroutine(a, true, true, false)) {
				bad++;
				continue;
			}
			disassemble(a);
			if (createFunction(a, String.format("cont_%06x", v)) != null) { made++; createdFns.add(v); }
		}
		log.println(String.format("continuation idiom: %d sites, %d new functions, %d targets rejected", sites, made, bad));
		return made;
	}

	int seedCodePointers(PrintWriter log) throws Exception {
		codeHi = codeAreaEnd();
		int idiomMade = seedIdioms(log);
		PseudoDisassembler pd = new PseudoDisassembler(currentProgram);
		InstructionIterator it = listing.getInstructions(true);
		List<long[]> found = new ArrayList<>();
		List<String> sites = new ArrayList<>();
		while (it.hasNext()) {
			Instruction ins = it.next();
			String m = ins.getMnemonicString().toLowerCase();
			if (!(m.equals("ld") || m.equals("lda")) || ins.getNumOperands() != 2) continue;
			Object[] o = ins.getOpObjects(1);
			if (o.length != 1 || !(o[0] instanceof Scalar)) continue;
			long v = ((Scalar) o[0]).getUnsignedValue();
			if (!inRom(v)) continue;
			String reg = ins.getDefaultOperandRepresentation(0);
			if (!reg.startsWith("X") && !reg.startsWith("RX")) continue; // 32-bit registers only
			Instruction n = ins.getNext();
			for (int k = 0; k < 3 && n != null; k++, n = n.getNext()) {
				String t = n.toString();
				boolean store = t.startsWith("ld (") && t.endsWith("," + reg);
				boolean icall = n.getFlowType().isComputed() && n.getNumOperands() > 0
					&& n.getDefaultOperandRepresentation(n.getNumOperands() - 1).equals(reg) && !t.contains("(");
				// Passed in a register to a direct call (e.g. task creation). Strings are passed
				// the same way, so only targets inside the code area count.
				boolean argcall = n.getFlowType().isCall() && !n.getFlowType().isComputed() && v < codeHi;
				if (store || icall || argcall) {
					found.add(new long[] { v });
					sites.add((store ? "stored@" : icall ? "regcall@" : "argcall@") + ins.getAddress());
					break;
				}
				if (n.getNumOperands() > 0 && n.getDefaultOperandRepresentation(0).equals(reg)) break;
				if (n.getFlowType().isJump() || n.getFlowType().isTerminal()) break;
			}
		}
		int made = 0;
		for (int i = 0; i < found.size(); i++) {
			long v = found.get(i)[0];
			codePtrs.computeIfAbsent(v, k -> new TreeSet<>()).add(sites.get(i));
			Address a = toAddr(v);
			if (fm.getFunctionContaining(a) != null || listing.getInstructionAt(a) != null) continue;
			if (rejected.contains(v)) continue;
			if (listing.getDefinedDataContaining(a) != null || !pd.checkValidSubroutine(a, true, true, false)) {
				rejected.add(v);
				continue;
			}
			disassemble(a);
			Function f = createFunction(a, String.format("cont_%06x", v));
			if (f != null) { made++; createdFns.add(v); }
		}
		return made + idiomMade;
	}

	// ---------- 3. BIOS calls ----------

	/** True if the function holding `site` switches to register bank 3 (`ldf 0x3`) before it. */
	boolean inBank3(Instruction site) {
		Function f = fm.getFunctionContaining(site.getAddress());
		if (f == null) return false;
		for (Instruction i : listing.getInstructions(f.getBody(), true)) {
			if (i.getAddress().compareTo(site.getAddress()) >= 0) break;
			if (i.toString().equals("ldf 0x3")) return true;
		}
		return false;
	}

	/**
	 * RW3 call number set before `site`, or -1. Follows straight-line code backwards. Plain
	 * W/WA/XWA count only when the function has switched to bank 3 with `ldf 0x3`.
	 */
	long biosNumber(Instruction site) {
		boolean bank3 = inBank3(site);
		Instruction p = site.getPrevious();
		for (int i = 0; i < 12 && p != null; i++, p = p.getPrevious()) {
			if (p.getFlowType().isTerminal() || p.getFlowType().isJump() && !p.getFlowType().isConditional()) return -1;
			if (p.getNumOperands() != 2 || p.toString().startsWith("ld (")) continue;
			String d = p.getDefaultOperandRepresentation(0);
			Object[] o = p.getOpObjects(1);
			boolean imm = o.length == 1 && o[0] instanceof Scalar && p.getMnemonicString().equalsIgnoreCase("ld");
			if (bank3 && (d.equals("W") || d.equals("WA") || d.equals("XWA"))) {
				d = d.equals("W") ? "RW_3" : "RWA_3";
			}
			if (d.equals("RW_3") || d.equals("RWA_3") || d.equals("XWA_3")) {
				if (!imm) return -1;
				long v = ((Scalar) o[0]).getUnsignedValue();
				return d.equals("RW_3") ? v & 0xFF : (v >> 8) & 0xFF;
			}
		}
		return -1;
	}

	void writeBiosCalls() throws Exception {
		Set<Function> wrappers = new LinkedHashSet<>();
		InstructionIterator it = listing.getInstructions(true);
		List<Instruction> swis = new ArrayList<>();
		while (it.hasNext()) {
			Instruction ins = it.next();
			if (ins.toString().equals("swi 0x1")) swis.add(ins);
			for (int i = 0; i < ins.getNumOperands(); i++) {
				for (Object o : ins.getOpObjects(i)) {
					if (o instanceof Scalar && ((Scalar) o).getUnsignedValue() == 0xFFFE00L) {
						Function f = fm.getFunctionContaining(ins.getAddress());
						if (f != null) wrappers.add(f);
					}
				}
			}
		}
		TreeMap<Long, TreeSet<String>> byNum = new TreeMap<>();
		PrintWriter d = new PrintWriter(new File(outDir, "bios_calls_detail.txt"));
		d.println("BIOS wrappers (functions that index the 0xFFFE00 jump table):");
		for (Function f : wrappers) {
			d.println("  " + f.getEntryPoint() + " " + f.getName());
			if (f.getSymbol().getSource() == SourceType.DEFAULT) f.setName("bios_call", SourceType.ANALYSIS);
		}
		List<Instruction> sitesAll = new ArrayList<>(swis);
		ReferenceManager rm = currentProgram.getReferenceManager();
		for (Function f : wrappers) {
			for (Reference r : rm.getReferencesTo(f.getEntryPoint())) {
				if (r.getReferenceType().isFlow()) {
					Instruction c = listing.getInstructionAt(r.getFromAddress());
					if (c != null) sitesAll.add(c);
				}
			}
		}
		List<String> outside = new ArrayList<>();
		for (Instruction s : sitesAll) {
			if (s.toString().startsWith("swi") && fm.getFunctionContaining(s.getAddress()) == null) {
				// e.g. a 0xF9 data byte reached by an over-long switch table; not a real call
				outside.add(String.format("%06x", s.getAddress().getOffset()));
				d.println(String.format("%s outside any function, ignored", s.getAddress()));
				continue;
			}
			long n = biosNumber(s);
			String kind = s.toString().startsWith("swi") ? "swi1" : "wrapper";
			byNum.computeIfAbsent(n, k -> new TreeSet<>()).add(String.format("%06x:%s", s.getAddress().getOffset(), kind));
			d.println(String.format("%s %-8s n=%s  %s", s.getAddress(), kind, n < 0 ? "?" : String.format("0x%02x", n),
				fm.getFunctionContaining(s.getAddress())));
		}
		d.close();

		PrintWriter c = new PrintWriter(new File(cfgDir, "bios_calls.txt"));
		c.println("# BIOS system calls made by Card Fighters 2 (number in RW3; table at 0xFFFE00 + 4*n).");
		c.println("# Generated by tools/ghidra/NgpcSeed.java. Columns: number name site_count sites(addr:kind)");
		c.println("# kind swi1 = `swi 1` instruction; wrapper = call to the game's bios_call routine.");
		c.println("# number ? = the call number is not a constant set in straight-line code before the site.");
		if (!outside.isEmpty()) {
			c.println("# Ignored `swi 1` decodings outside any function (data): " + String.join(",", outside));
		}
		for (var e : byNum.entrySet()) {
			long n = e.getKey();
			String name = n < 0 ? "?" : n < BIOS.length ? BIOS[(int) n] : "UNKNOWN";
			c.println(String.format("%s %s %d %s", n < 0 ? "?" : String.format("0x%02x", n), name, e.getValue().size(),
				String.join(",", e.getValue())));
		}
		c.close();
	}

	// ---------- outputs ----------

	void writeVectors() throws Exception {
		PrintWriter c = new PrintWriter(new File(cfgDir, "interrupt_handlers.txt"));
		c.println("# Interrupt handler pointers the game writes into the RAM vector table 0x6FB8-0x6FFF.");
		c.println("# Generated by tools/ghidra/NgpcSeed.java. Columns: slot_addr slot handler sources");
		for (var e : vectors.entrySet()) {
			String slot = SLOTS[(int) ((e.getKey() - 0x6FB8L) / 4)];
			for (var h : e.getValue().entrySet()) {
				c.println(String.format("%04x %s %06x %s", e.getKey(), slot, h.getKey(), String.join(",", h.getValue())));
			}
		}
		c.close();
	}

	void writeCodePointers() throws Exception {
		PrintWriter c = new PrintWriter(new File(cfgDir, "code_pointers.txt"));
		c.println("# ROM code addresses the game stores to memory or calls through a register");
		c.println("# (task continuations, callbacks). Generated by tools/ghidra/NgpcSeed.java.");
		c.println("# Columns: target status sites. status: fn = function entry, inside:<fn> = inside a");
		c.println("# function body, code = instruction not in a function, rejected = did not decode as a subroutine.");
		for (var e : codePtrs.entrySet()) {
			Address a = toAddr(e.getKey());
			String st;
			Function f = fm.getFunctionContaining(a);
			if (fm.getFunctionAt(a) != null) st = "fn";
			else if (f != null) st = String.format("inside:%06x", f.getEntryPoint().getOffset());
			else if (listing.getInstructionAt(a) != null) st = "code";
			else st = "rejected";
			c.println(String.format("%06x %s %s", e.getKey(), st, String.join(",", e.getValue())));
		}
		c.close();
	}

	/**
	 * Instructions with an operand in 0x2E0000-0x2E1FFF (the pointer table that holds the
	 * 0x2E0FBC strings starts at 0x2E0000), plus the callers of each function containing one.
	 */
	void writeTextTableRefs() throws Exception {
		PrintWriter d = new PrintWriter(new File(outDir, "text_table_refs.txt"));
		ReferenceManager rm = currentProgram.getReferenceManager();
		Set<Function> users = new LinkedHashSet<>();
		InstructionIterator it = listing.getInstructions(true);
		while (it.hasNext()) {
			Instruction ins = it.next();
			for (int i = 0; i < ins.getNumOperands(); i++) {
				for (Object o : ins.getOpObjects(i)) {
					long v = o instanceof Scalar ? ((Scalar) o).getUnsignedValue()
						: o instanceof Address ? ((Address) o).getOffset() : -1;
					if (v >= 0x2E0000L && v < 0x2E2000L) {
						Function f = fm.getFunctionContaining(ins.getAddress());
						d.println(String.format("%s %-30s  in %s (operand 0x%06x)", ins.getAddress(), ins, f, v));
						if (f != null) users.add(f);
					}
				}
			}
		}
		for (Function f : users) {
			List<String> callers = new ArrayList<>();
			for (Reference r : rm.getReferencesTo(f.getEntryPoint())) {
				if (!r.getReferenceType().isCall()) continue;
				Function c = fm.getFunctionContaining(r.getFromAddress());
				callers.add(r.getFromAddress() + (c == null ? "" : "(" + c.getName() + ")"));
			}
			d.println(String.format("callers of %s (%d): %s", f.getName(), callers.size(), String.join(" ", callers)));
		}
		d.close();
	}
}
