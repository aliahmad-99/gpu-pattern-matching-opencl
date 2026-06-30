// all (target: patternAll) — runs EVERY variant in one go, into one CSV.

//  ./patternAll -p <platform> -d <device> -s <N> -e <plantOffset>
#include "common.hpp"
using namespace std;

int main(int argc, char** argv){
    if (argsContainsOption('h', argc, argv) || argsContainsUnknownOption("dhpse", argc, argv)) {
        cout << "Usage: " << argv[0] << " -p <platform> -d <device> -s <N> -e <plantOffset>\n";
        return 0;
    }
    try {
        pm::Build h(argc, argv, "all_results.csv");

       
        // solver ladder (each writes dst[] and is verified against the CPU reference)
        h.runDst("naive",        "pmNaive",            false); //naive
        h.runDst("naiveUnroll", "pmNaiveUnroll", false);   //  inner-loop unroll

        h.runDst("constant",     "pmConstant",         false); //constant memory

        h.runDst("local",        "pmLocal",            true); //local memory
        h.runDst("multiElem",    "pmMultiElem",        false);   // contiguous (uncoalesced)
        h.runDst("multiElemStr", "pmMultiElemStrided", false);   // strided (coalesced) - the fix
        h.runVec2();                                             // float2 vectorisation

        // bottleneck-isolation probes (timing only)
        h.runProbe("memoryOnly",  "pmMemoryOnly");
        h.runProbe("computeOnly", "pmComputeOnly");

        // early-exit experiment (control vs early exit; add -e to plant a match)
        h.runAtomic("atomicNoExit", "pmAtomicNoExit");
        h.runAtomic("earlyExit",    "pmEarlyExit");

        cout << "\nResults written to all_results.csv\n";
        return 0;
    }
    catch (cl::Error& e) { cerr << e.what() << ": " << jc::readableStatus(e.err()) << "\n"; return 3; }
    catch (exception& e) { cerr << e.what() << "\n"; return 2; }
    catch (...)          { cerr << "Unexpected error.\n"; return 1; }
}
