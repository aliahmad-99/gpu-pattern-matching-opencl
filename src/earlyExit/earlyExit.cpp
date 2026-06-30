// earlyExit — see common.hpp
#include "common.hpp"
using namespace std;
int main(int argc, char** argv){
    if (argsContainsOption('h', argc, argv) || argsContainsUnknownOption("dhpse", argc, argv)) {
        cout << "Usage: " << argv[0] << " -p <platform> -d <device> -s <N> -e <plantOffset>\n";
        return 0;
    }
    try {
        pm::Build h(argc, argv, "earlyExit_results.csv");
        h.runAtomic("atomicNoExit", "pmAtomicNoExit");
        h.runAtomic("earlyExit",    "pmEarlyExit");
        cout << "\nResults written to earlyExit_results.csv\n";
        return 0;
    }
    catch (cl::Error& e) { cerr << e.what() << ": " << jc::readableStatus(e.err()) << "\n"; return 3; }
    catch (exception& e) { cerr << e.what() << "\n"; return 2; }
    catch (...)          { cerr << "Unexpected error.\n"; return 1; }
}
