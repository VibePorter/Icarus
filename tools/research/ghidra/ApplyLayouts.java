// Gives classes the fields of layouts.tsv and makes their methods __thiscall, so that the exported code has field names. Argument: layouts.tsv
//@category Icarus
import ghidra.app.script.GhidraScript;
import ghidra.app.util.NamespaceUtils;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.nio.file.*;
import java.util.*;

public class ApplyLayouts extends GhidraScript {
	public void run() throws Exception {
		Map<String, List<String[]>> classes = new LinkedHashMap<>();
		List<String[]> methods = new ArrayList<>();
		for (String line : Files.readAllLines(Path.of(getScriptArgs()[0]))) {
			String[] f = line.split("\t");
			if (line.startsWith("#") || f.length < 3) continue;
			if (f[0].equals("this")) methods.add(f); else classes.computeIfAbsent(f[0], k -> new ArrayList<>()).add(f);
		}
		DataTypeManager types = currentProgram.getDataTypeManager();
		Map<String, Structure> made = new HashMap<>();
		int fields = 0, count = 0;
		for (var e : classes.entrySet()) { // a class that is a field of another must come first in the file
			int size = 0;
			for (String[] f : e.getValue()) size = Math.max(size, Integer.parseInt(f[1], 16) + type(f[2], made).getLength());
			if (e.getKey().equals("SenseManager")) size = Math.max(size, 0x240);
			if (e.getKey().equals("ThreatManager")) size = Math.max(size, 0xB8);
			StructureDataType s = new StructureDataType(CategoryPath.ROOT, e.getKey(), size, types);
			s.replaceAtOffset(0, PointerDataType.dataType, 4, "vtable", null);
			for (String[] f : e.getValue()) { DataType t = type(f[2], made); s.replaceAtOffset(Integer.parseInt(f[1], 16), t, t.getLength(), f[3], f[4]); fields++; }
			made.put(e.getKey(), (Structure) types.addDataType(s, DataTypeConflictHandler.REPLACE_HANDLER));
		}
		for (String[] f : methods) {
			Function function = getFunctionAt(toAddr(Long.parseLong(f[2], 16)));
			if (function == null) { println("no function at " + f[2]); continue; }
			if (function.getParentNamespace().isGlobal()) function.setParentNamespace(NamespaceUtils.createNamespaceHierarchy(f[1], null, currentProgram, SourceType.USER_DEFINED));
		}
		for (String name : classes.keySet()) {
			Namespace space = getNamespace(null, name);
			if (space == null) { println("no class " + name); continue; }
			if (!(space instanceof GhidraClass)) space = NamespaceUtils.convertNamespaceToClass(space);
			for (Symbol symbol : currentProgram.getSymbolTable().getSymbols(space))
				if (symbol.getObject() instanceof Function function) { function.setCallingConvention("__thiscall"); count++; }
		}
		println("ApplyLayouts: classes " + made.size() + ", fields " + fields + ", methods " + count);
	}

	DataType type(String name, Map<String, Structure> made) {
		if (name.endsWith("*")) { DataType t = made.get(name.substring(0, name.length() - 1)); return new PointerDataType(t == null ? VoidDataType.dataType : t, 4); }
		if (made.containsKey(name)) return made.get(name);
		return name.equals("float") ? FloatDataType.dataType : name.equals("byte") ? ByteDataType.dataType : name.equals("short") ? ShortDataType.dataType : IntegerDataType.dataType;
	}
}
