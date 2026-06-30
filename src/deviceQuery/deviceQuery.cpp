#include <exception>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32  // Windows: Use OpenCL 1.x headers
#include <CL/cl.hpp>
#else  // Linux/macOS: Use OpenCL 2.x headers
#include <CL/opencl.hpp>
#endif

#include <JC/openCLUtil.hpp>
#include <JC/util.h>

using namespace std;
bool PRESS_KEY_TO_CLOSE_WINDOW = false; // when running from within visual studio

int main(int argc, char *argv[])
{
    try {

        vector<cl::Platform> platforms;
        cl::Platform::get(&platforms);

        for (unsigned int p = 0; p < platforms.size(); ++p) {
            

			jc::showPlatform(platforms[p], p);

            vector<cl::Device> devices;
            platforms[p].getDevices(CL_DEVICE_TYPE_ALL, &devices);

            for (unsigned int d = 0; d < devices.size(); ++d) {
				jc::showDevice(devices[d], d);

				unsigned int mem = jc::localMemorySize(devices[d]);
		//		cout << "Local mem size = " << mem << "Bytes, nbr compute units "<< jc::nbrComputeUnits(devices[d]) << endl;
            }
        }
    }
 //   catch (cl::Error &e) {
 //       cerr << e.what() << ":" << jc::readableStatus(e.err());
//		if (PRESS_KEY_TO_CLOSE_WINDOW) { cout << endl << "Press ENTER to close window..."; char c = cin.get(); }
//
  //      return 1;
  //  }
    catch (exception& e) {
        cerr << e.what();
		if (PRESS_KEY_TO_CLOSE_WINDOW) { cout << endl << "Press ENTER to close window..."; char c = cin.get(); }

        return 2;
    }
    catch (...) {
        cerr << "Unforeseen error";
		if (PRESS_KEY_TO_CLOSE_WINDOW) { cout << endl << "Press ENTER to close window..."; char c = cin.get(); }

        return 3;
    }
	if (PRESS_KEY_TO_CLOSE_WINDOW) { cout << endl << "Press ENTER to close window..."; char c = cin.get(); }
	return 0;
}
