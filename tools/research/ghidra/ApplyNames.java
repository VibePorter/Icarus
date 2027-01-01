// Gives functions the names and notes that the source of Icarus has for them. Arguments: names.tsv, natnames.tsv, classnames.tsv. The first name of an address counts.
// Names that begin with script_ or end with ::vfN are generated and never replace others that somebody gave in the window
//@category Icarus
import ghidra.app.script.GhidraScript;
import ghidra.app.util.NamespaceUtils;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.nio.file.*;
import java.util.*;

public class ApplyNames extends GhidraScript {
	public void run() throws Exception {
		Map<Long, String> names = new TreeMap<>();
		Map<Long, StringBuilder> notes = new TreeMap<>();
		for (String file : getScriptArgs()) for (String line : Files.readAllLines(Path.of(file))) {
			String[] f = line.split("\t", 4);
			long at = Long.parseLong(f[0], 16);
			if (!f[1].isEmpty()) names.putIfAbsent(at, f[1].replace('~', '_'));
			notes.computeIfAbsent(at, k -> new StringBuilder("Icarus:")).append("\n").append(f[2]).append(": ").append(f[3]);
		}
		int named = 0, noted = 0, skipped = 0;
		for (var e : notes.entrySet()) {
			Address at = toAddr(e.getKey());
			if (!currentProgram.getMemory().contains(at)) { skipped++; continue; }
			boolean code = currentProgram.getMemory().getBlock(at).isExecute();
			Function function = getFunctionContaining(at);
			if (code && function == null) { disassemble(at); function = createFunction(at, null); }
			String name = names.get(e.getKey());
			if (name != null && !(code && (function == null || !function.getEntryPoint().equals(at)))) {
				int cut = name.lastIndexOf("::");
				try {
					Namespace space = cut < 0 ? null : NamespaceUtils.createNamespaceHierarchy(name.substring(0, cut), null, currentProgram, SourceType.USER_DEFINED);
					String leaf = cut < 0 ? name : name.substring(cut + 2);
					if (code && generated(name) && function.getSymbol().getSource() == SourceType.USER_DEFINED && !generated(function.getName(true))) println("kept " + function.getName(true));
					else if (code) { if (space != null) function.setParentNamespace(space); function.setName(leaf, SourceType.USER_DEFINED); }
					else if (!leaf.equals("vtable_or_ctor")) createLabel(at, leaf, space, true, SourceType.USER_DEFINED);
					named++;
				} catch (Exception x) { println("name " + name + " at " + at + ": " + x.getMessage()); }
			}
			if (code) { currentProgram.getListing().setComment(at, function != null && function.getEntryPoint().equals(at) ? CommentType.PLATE : CommentType.PRE, e.getValue().toString()); }
			else currentProgram.getListing().setComment(at, CommentType.PLATE, e.getValue().toString());
			noted++;
		}
		println("ApplyNames: named " + named + ", notes at " + noted + ", outside " + skipped);
	}

	boolean generated(String name) { return name.startsWith("script_") || name.matches(".*::vf\\d+(@\\w+)?"); }
}
