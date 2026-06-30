// constant 
#include "common.hpp"
using namespace std;
int main(int argc, char** argv){
    if (argsContainsOption('h', argc, argv) || argsContainsUnknownOption("dhpse", argc, argv)) {
        cout << "Usage: " << argv[0] << " -p <platform> -d <device> -s <N> -e <plantOffset>\n";
        return 0;
    }
    try {
        pm::Build h(argc, argv, "constant_results.csv");
        h.runDst("constant",  "pmConstant",  false);
        cout << "\nResults written to constant_results.csv\n";
        return 0;
    }
    catch (cl::Error& e) { cerr << e.what() << ": " << jc::readableStatus(e.err()) << "\n"; return 3; }
    catch (exception& e) { cerr << e.what() << "\n"; return 2; }
    catch (...)          { cerr << "Unexpected error.\n"; return 1; }
}
