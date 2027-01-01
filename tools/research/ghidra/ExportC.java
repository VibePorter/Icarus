// Decompiles everything to text that can be searched. Arguments: output directory, threads
//@category Icarus
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.*;

public class ExportC extends GhidraScript {
	public void run() throws Exception {
		Path out = Path.of(getScriptArgs()[0]), code = out.resolve("code");
		int threads = Integer.parseInt(getScriptArgs()[1]);
		Files.createDirectories(code);
		List<Function> all = new ArrayList<>();
		for (Function f : currentProgram.getFunctionManager().getFunctions(true)) if (!f.isExternal()) all.add(f);
		String[] text = new String[all.size()];
		AtomicInteger next = new AtomicInteger(), failed = new AtomicInteger();
		ExecutorService pool = Executors.newFixedThreadPool(threads);
		List<Future<?>> jobs = new ArrayList<>();
		for (int t = 0; t < threads; t++) jobs.add(pool.submit(() -> {
			DecompInterface d = new DecompInterface();
			d.toggleCCode(true); d.toggleSyntaxTree(false); d.setSimplificationStyle("decompile");
			d.openProgram(currentProgram);
			for (int i; (i = next.getAndIncrement()) < text.length && !monitor.isCancelled();) {
				DecompileResults r = d.decompileFunction(all.get(i), 60, monitor);
				if (r != null && r.decompileCompleted()) text[i] = r.getDecompiledFunction().getC().replace("\r\n", "\n");
				else { failed.incrementAndGet(); text[i] = "// not decompiled: " + (r == null ? "" : r.getErrorMessage().trim()) + "\n"; }
			}
			d.dispose();
		}));
		for (Future<?> j : jobs) j.get();
		pool.shutdown();
		Map<Long, StringBuilder> files = new TreeMap<>();
		try (PrintWriter index = writer(out.resolve("functions.tsv")); PrintWriter vt = writer(out.resolve("vtables.tsv")); PrintWriter st = writer(out.resolve("strings.tsv"))) {
			index.println("address\tsize\tname\tcalled from (functions)\trefs from data");
			for (int i = 0; i < text.length; i++) {
				Function f = all.get(i);
				long at = f.getEntryPoint().getOffset();
				TreeSet<String> callers = new TreeSet<>(); int data = 0;
				for (Reference r : getReferencesTo(f.getEntryPoint())) {
					Function c = getFunctionContaining(r.getFromAddress());
					if (c != null) callers.add(c.getEntryPoint().toString().replaceFirst("^0+", "")); else data++;
				}
				List<String> some = new ArrayList<>(callers); int n = some.size();
				String list = String.join(",", some.subList(0, Math.min(n, 60))) + (n > 60 ? ",... " + n : "");
				index.printf("%x\t%d\t%s\t%s\t%d%n", at, f.getBody().getNumAddresses(), f.getName(true), list, data);
				files.computeIfAbsent(at >> 16, k -> new StringBuilder()).append(String.format("//==== 0x%x %s | from: %s%n", at, f.getName(true), list).replace("\r", "")).append(text[i].trim()).append("\n\n");
			}
			for (Symbol s : currentProgram.getSymbolTable().getAllSymbols(true)) {
				if (!s.getName().startsWith("vftable")) continue;
				StringBuilder row = new StringBuilder(s.getAddress() + "\t" + s.getParentNamespace().getName(true));
				Address a = s.getAddress();
				for (int k = 0; k < 400; k++, a = a.add(4)) {
					if (k > 0 && currentProgram.getSymbolTable().hasSymbol(a) && currentProgram.getReferenceManager().hasReferencesTo(a)) break;
					Function f; try { f = getFunctionAt(toAddr(getInt(a) & 0xffffffffL)); } catch (Exception x) { break; }
					if (f == null) break;
					row.append("\t").append(f.getEntryPoint().toString().replaceFirst("^0+", ""));
				}
				vt.println(row);
			}
			for (Data d : currentProgram.getListing().getDefinedData(true)) if (d.hasStringValue()) {
				TreeSet<String> users = new TreeSet<>();
				for (Reference r : getReferencesTo(d.getAddress())) { Function c = getFunctionContaining(r.getFromAddress()); if (c != null) users.add(c.getEntryPoint().toString().replaceFirst("^0+", "")); }
				st.println(d.getAddress() + "\t" + String.join(",", users) + "\t" + String.valueOf(d.getValue()).replaceAll("[\t\r\n]", " "));
			}
		}
		for (var e : files.entrySet()) Files.writeString(code.resolve(String.format("%x0000.c", e.getKey())), e.getValue());
		println("ExportC: " + text.length + " functions, " + failed.get() + " not decompiled");
	}
	static PrintWriter writer(Path p) throws IOException { return new PrintWriter(Files.newBufferedWriter(p)); }
}
