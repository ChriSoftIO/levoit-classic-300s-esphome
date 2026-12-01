import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import java.io.*;

public class ExportFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        File out = new File("/root/levoit/firmware_analysis/reports/functions.txt");
        PrintWriter pw = new PrintWriter(new FileWriter(out));
        FunctionManager fm = currentProgram.getFunctionManager();
        int n = 0;
        for (Function f : fm.getFunctions(true)) {
            AddressSetView body = f.getBody();
            pw.println(f.getEntryPoint() + "\t" + f.getName() + "\t" + body.getMinAddress() + "\t" + body.getMaxAddress());
            n++;
        }
        pw.close();
        println("wrote " + n + " functions to " + out);
    }
}
