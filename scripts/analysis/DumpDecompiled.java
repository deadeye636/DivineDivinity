// Ghidra script: writes the decompiled code of all functions to the file given as argument.
// analyzeHeadless <project folder> <name> -import <file.dll> -scriptPath scripts/analysis -postScript DumpDecompiled.java <out.c>
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;
public class DumpDecompiled extends GhidraScript {
  public void run() throws Exception {
    DecompInterface d = new DecompInterface(); d.openProgram(currentProgram);
    PrintWriter w = new PrintWriter(new FileWriter(getScriptArgs()[0]));
    for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
      if (monitor.isCancelled()) break;
      DecompileResults r = d.decompileFunction(f, 30, monitor);
      w.println("//// " + f.getEntryPoint() + " " + f.getName());
      if (r.getDecompiledFunction() != null) w.println(r.getDecompiledFunction().getC());
    }
    w.close();
  }
}
