// =============================================================================
// common.hpp
//
// Shared code for all the pattern matching versions. Every version has its own
// small .cpp with its own main(), but they all include this file. 

// Command line flags: -p platform  -d device  -s N (history size)  -e plant offset
// =============================================================================
#ifndef PM_COMMON_HPP
#define PM_COMMON_HPP

#include <exception>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <chrono>
#include <iomanip>
#include <cstring>
#include <limits>
#include <cmath>

#define __CL_ENABLE_EXCEPTIONS
#ifdef _WIN32
#include <CL/cl.hpp> //windows opencl
#else
#include <CL/opencl.hpp> //linux/mac opencl
#endif
#include <JC/util.h>
#include <JC/openCLUtil.hpp>

bool PRESS_KEY_TO_CLOSE_WINDOW = false;

namespace pm {

using std::vector; using std::string; using std::cout; using std::ofstream;

static const int   M   = 1000;     // query size fixed length
static const float INF = 1e30f; // A massive number representing infinity for our minimum searches

// Generates the history arrays (hA, hB) and query arrays (qA, qB)
inline void generateData(vector<float>& hA, vector<float>& hB,
                         vector<float>& qA, vector<float>& qB, int N) {

    // resize vectors to N and M
    hA.resize(N);
    hB.resize(N);
     qA.resize(M);
     qB.resize(M);
    srand(50); // same seed every time
    //fills array with numbers between 0 and 99 using floats (rand%100)
    //floats because GPU use float math
    //using whole numbers to prevent mismatch between GPU and CPU calculations
    for (int i = 0; i < N; i++) { 
        hA[i]=(float)(rand()%100); 
        hB[i]=(float)(rand()%100); 
    }
    for (int i = 0; i < M; i++) { 
        qA[i]=(float)(rand()%100);
         qB[i]=(float)(rand()%100); 
        }
}
// for the early exit experiemnt
//copy the query into the history at a chosen spot so there is a
// perfect match (distance 0) there. Used to test the early exit.
// used by -e in command line
inline void plantMatch(vector<float>& hA, vector<float>& hB,
                       const vector<float>& qA, const vector<float>& qB, int N, int off) {
    //if offset out of bounds
    if (off < 0 || off > N - M) return;
    for (int j = 0; j < M; ++j) { 
        hA[off+j]=qA[j]; hB[off+j]=qB[j];
     }
}

//the normal CPU version. Slides the query over the whole history and
// keeps the smallest distance. This is the answer the GPU must match.
inline float cpuNaive(const vector<float>&hA,const vector<float>&hB,
                      const vector<float>&qA,const vector<float>&qB,int N){
    float best=INF; // start with INF
    //slide the window goes from 0 to N-M
    for(int i=0;i<=N-M;i++){ 
        float d=0;
        //calculate the distance , fabsf: absolute of floating number
        for(int j=0;j<M;j++) d+=fabsf(hA[i+j]-qA[j])+fabsf(hB[i+j]-qB[j]);
        // update minimum found
        if(d<best)best=d; }
    return best; // use this value to compare with GPU
}

// same as cpuNaive but stops adding as soon as the distance is already
// bigger than the best one found. CPU equivalent of early exit
inline float cpuEarly(const vector<float>&hA,const vector<float>&hB,
                      const vector<float>&qA,const vector<float>&qB,int N){
    float best=INF;
    for(int i=0;i<=N-M;i++){
        float d=0;
        for(int j=0;j<M;j++){ 
            d+=fabsf(hA[i+j]-qA[j])+fabsf(hB[i+j]-qB[j]);
            // if distance 'd' is worse than best then break.
            if(d>=best)break; 
        }
        if(d<best)best=d; }
    return best;
}

//  turn a time into GFLOP/s (work done / time).
//(N - M) × M × 6
//(N - M) is the number of valid sliding-window positions.
//M is the number of inner-loop iterations per position.
//6 is the FLOPs per inner iteration: 2 subtracts, 2 absolutes, 2 adds (one set per stream α and β, two streams).
inline double gflops(long long N, double sec){ double ops=(double)(N-M)*M*6.0; return ops/sec/1e9; }
//  turn a time into GB/s (bytes read / time).
//N × 2 × 4 bytes (two streams, 4 bytes per float)
// assuming each history element is read once
inline double gbs   (long long N, double sec){ double b=(double)N*2*sizeof(float); return b/sec/1e9; }


// Build 
//sets everything up at once: picks the GPU, builds kernels,makes data copies the buffer to GPU
struct Build {
    // N : problem size
    // PLANT : planted match offset position or -1 for none
    // numOffsets : number of sliding windows positions (N-M+1)
    int N, PLANT, numOffsets; 
    // OpenCL variables (device, environment, queue(pipeline), program(patternKernels.ocl))
    cl::Device device; 
    cl::Context context;
    cl::CommandQueue queue; 
    cl::Program program;

    // host side data   
    // hAB and qAB are float2
    vector<float> hA,hB,qA,qB, hAB,qAB;
    float refMin; double cpuNaiveSec;
    //buffer GPUSide
    //bufBest is single it for early exit
    //bufPartial is per-group min output for reduction kernel
    cl::Buffer bufHA,bufHB,bufQA,bufQB,bufD,bufBest,bufHAB,bufQAB,bufPartial;
    
    int numGroupsRed; vector<float> partial; cl::Kernel kReduce;
    ofstream csv;
    const unsigned int local_sizes[6] = {32,64,128,256,512,1024}; // work-groups sizes
    // reduction kernel
    static const int LS_RED = 256;

    //setup : get cmd line arguemnts -p platform -d device -s size N
    Build(int argc, char** argv, const string& csvName) {
        const string kernel_file("patternKernels.ocl");
        int PLATFORM_ID = defaultOrViaArgs(0, 'p', argc, argv);
        int DEVICE_ID   = defaultOrViaArgs(0, 'd', argc, argv);
        N     = defaultOrViaArgs(1000000, 's', argc, argv); //default N
        PLANT = defaultOrViaArgs(-1, 'e', argc, argv);
        numOffsets = N - M + 1;
        //1. intialize opencl with profiling to time kernels
        device  = jc::getDevice(PLATFORM_ID, DEVICE_ID, PRESS_KEY_TO_CLOSE_WINDOW);
        context = cl::Context(device);
        queue   = cl::CommandQueue(context, device, CL_QUEUE_PROFILING_ENABLE);
        // compile patternKernels.ocl
        program = jc::buildProgram(kernel_file, context, device);

        cout << "Device: " << jc::deviceName(device) << " | N=" << N << " M=" << M
             << (PLANT>=0 ? (" | planted match @"+std::to_string(PLANT)) : "") << "\n";
        // generate data 
        generateData(hA,hB,qA,qB,N);
        // if we put a match
        if (PLANT >= 0) plantMatch(hA,hB,qA,qB,N,PLANT);

        // 2. run the CPU version: gives the correct answer and the baseline time
        auto c1 = std::chrono::high_resolution_clock::now();
        refMin = cpuNaive(hA,hB,qA,qB,N);
        auto c2 = std::chrono::high_resolution_clock::now();
        cpuNaiveSec = std::chrono::duration<double>(c2-c1).count();
        float refEarly = cpuEarly(hA,hB,qA,qB,N);


        cout << std::fixed << std::setprecision(2)
             << "CPU naive : " << cpuNaiveSec*1000 << " ms  min=" << refMin
             << "  (early-exit min=" << refEarly << ")\n\n";

        //3. make the GPU buffers and send the data over (allocate ram on GPU   )
        bufHA = cl::Buffer(context, CL_MEM_READ_ONLY,  N*sizeof(cl_float));
        bufHB = cl::Buffer(context, CL_MEM_READ_ONLY,  N*sizeof(cl_float));
        bufQA = cl::Buffer(context, CL_MEM_READ_ONLY,  M*sizeof(cl_float));
        bufQB = cl::Buffer(context, CL_MEM_READ_ONLY,  M*sizeof(cl_float));
        //write distances
        bufD  = cl::Buffer(context, CL_MEM_WRITE_ONLY, (size_t)numOffsets*sizeof(cl_float));

        bufBest = cl::Buffer(context, CL_MEM_READ_WRITE, sizeof(cl_int));
        // transfer from CPU to GPU
        // CL_TRUE means blocking. CPU stops and waits until transfer is done
        queue.enqueueWriteBuffer(bufHA, CL_TRUE, 0, N*sizeof(cl_float), hA.data());
        queue.enqueueWriteBuffer(bufHB, CL_TRUE, 0, N*sizeof(cl_float), hB.data());
        queue.enqueueWriteBuffer(bufQA, CL_TRUE, 0, M*sizeof(cl_float), qA.data());
        queue.enqueueWriteBuffer(bufQB, CL_TRUE, 0, M*sizeof(cl_float), qB.data());

        // packed float2 copies (both variables together) for the vec2 version
        hAB.resize(2*(size_t)N); qAB.resize(2*(size_t)M);
        for (int k=0;k<N;++k){ hAB[2*k]=hA[k]; hAB[2*k+1]=hB[k]; }
        for (int k=0;k<M;++k){ qAB[2*k]=qA[k]; qAB[2*k+1]=qB[k]; }
        bufHAB = cl::Buffer(context, CL_MEM_READ_ONLY, (size_t)N*sizeof(cl_float2));
        bufQAB = cl::Buffer(context, CL_MEM_READ_ONLY, (size_t)M*sizeof(cl_float2));
        queue.enqueueWriteBuffer(bufHAB, CL_TRUE, 0, (size_t)N*sizeof(cl_float2), hAB.data());
        queue.enqueueWriteBuffer(bufQAB, CL_TRUE, 0, (size_t)M*sizeof(cl_float2), qAB.data());

        // space for the reduction (finding the min on the GPU)
        numGroupsRed = (numOffsets + LS_RED - 1)/LS_RED;
        bufPartial = cl::Buffer(context, CL_MEM_WRITE_ONLY, numGroupsRed*sizeof(cl_float));
        partial.resize(numGroupsRed);
        kReduce = cl::Kernel(program, "reduceMin");

        csv.open(csvName.c_str());
        csv << "variant,local_size,kernel_ms,endtoend_ms,min,correct,gflops,gbs,"
               "speedup_kernel,speedup_endtoend\n";
        cout << " variant       | LS  | kernel_ms | e2e_ms | min       | ok | GFLOP/s | GB/s  | spdK | spdE\n";
        cout << "---------------+-----+-----------+--------+-----------+----+---------+-------+------+-----\n";
    }

    // find the smallest distance on the GPU. The reduction kernel gives
    // one min per group
    float gpuMin(unsigned int /*ls*/) {
        kReduce.setArg(0, bufD);
        kReduce.setArg(1, bufPartial);
        kReduce.setArg<cl_uint>(2, numOffsets);
        cl::NDRange g((((numOffsets + LS_RED -1)/LS_RED))*LS_RED), l(LS_RED);
        jc::runAndTimeKernel(kReduce, queue, g, l);
        queue.enqueueReadBuffer(bufPartial, CL_TRUE, 0, numGroupsRed*sizeof(cl_float), partial.data());
        float m=INF; 
        for(int k=0;k<numGroupsRed;++k) m=fmin(m,partial[k]);
        return m;
    }

    // run a normal kernel (one that writes all the distances) for every
    // work-group size. times it, finds the min, checks it, and writes a CSV row.
    void runDst(const char* name, const char* kname, bool hasLocalTile) {
        cl::Kernel k(program, kname);
        //test different sizes
        for (unsigned int ls : local_sizes) {
            k.setArg<cl::Buffer>(0, bufHA);
            k.setArg<cl::Buffer>(1, bufHB);
            k.setArg<cl::Buffer>(2, bufQA);
            k.setArg<cl::Buffer>(3, bufQB);
            k.setArg<cl::Buffer>(4, bufD);
            k.setArg<cl_uint>(5, (cl_uint)N);
            k.setArg<cl_uint>(6, (cl_uint)M);

            // if kernel uses local memory, allocate the memory space
            // we pass nullptr just to allocate space, not to pass data
            if (hasLocalTile) {                       // local memory version needs the tile size
                size_t tileBytes = (ls + M - 1)*sizeof(cl_float);
                k.setArg(7, tileBytes, nullptr);
                k.setArg(8, tileBytes, nullptr);
            }
            // the multi-element versions do 4 offsets per thread, so fewer threads
            int items = (strcmp(kname,"pmMultiElem")==0 ||
                         strcmp(kname,"pmMultiElemStrided")==0)
                      ? (numOffsets + 4 - 1)/4 : numOffsets;
            //sets up execution grid, local(ls), global: total number of threads
            cl::NDRange global((((items + ls -1)/ls))*ls), local(ls);

            // kernel time only: run 5 times only to warm up GPU
            // take minimum time 
            queue.finish();
            cl_ulong best_ns = std::numeric_limits<cl_ulong>::max();
            for(int r=0;r<5;++r){ 
                cl_ulong t=jc::runAndTimeKernel(k,queue,global,local);
                if(t<best_ns)best_ns=t;
                 }
            double kernel_ms = best_ns/1e6;

            // end to end time: run + find min + read back (includes transfers)
            queue.finish();
            auto e1=std::chrono::high_resolution_clock::now();
            jc::runAndTimeKernel(k,queue,global,local);
            float gmin = gpuMin(ls);
            queue.finish();
            auto e2=std::chrono::high_resolution_clock::now();
            double e2e_ms = std::chrono::duration<double>(e2-e1).count()*1000;

            logRow(name, ls, kernel_ms, e2e_ms, gmin, best_ns, true);
        }
    }

    //  same idea as runDst but for the vec2 kernel, which takes the
    // packed float2 buffers instead of the separate hA/hB ones.
    void runVec2() {
        cl::Kernel k(program, "pmVec2");
        for (unsigned int ls : local_sizes) {
            k.setArg<cl::Buffer>(0, bufHAB);
            k.setArg<cl::Buffer>(1, bufQAB);
            k.setArg<cl::Buffer>(2, bufD);
            k.setArg<cl_uint>(3, (cl_uint)N);
            k.setArg<cl_uint>(4, (cl_uint)M);
            cl::NDRange global((((numOffsets + ls -1)/ls))*ls), local(ls);
            queue.finish();
            cl_ulong best_ns = std::numeric_limits<cl_ulong>::max();
            for(int r=0;r<5;++r){ cl_ulong t=jc::runAndTimeKernel(k,queue,global,local);
                                  if(t<best_ns)best_ns=t; }
            double kernel_ms = best_ns/1e6;
            queue.finish();
            auto e1=std::chrono::high_resolution_clock::now();
            jc::runAndTimeKernel(k,queue,global,local);
            float gmin = gpuMin(ls);
            queue.finish();
            auto e2=std::chrono::high_resolution_clock::now();
            double e2e_ms = std::chrono::duration<double>(e2-e1).count()*1000;
            logRow("vec2", ls, kernel_ms, e2e_ms, gmin, best_ns, true);
        }
    }

    // the test-only kernels (memoryOnly / computeOnly). These don't give
    // the real answer, so only to check the time
    // no checking and no speedup
    void runProbe(const char* name, const char* kname) {
        cl::Kernel k(program, kname);
        for (unsigned int ls : local_sizes) {
            k.setArg<cl::Buffer>(0, bufHA);
            k.setArg<cl::Buffer>(1, bufHB);
            k.setArg<cl::Buffer>(2, bufQA);
            k.setArg<cl::Buffer>(3, bufQB);
            k.setArg<cl::Buffer>(4, bufD);
            k.setArg<cl_uint>(5, (cl_uint)N);
            k.setArg<cl_uint>(6, (cl_uint)M);
            cl::NDRange global((((numOffsets + ls -1)/ls))*ls), local(ls);
            queue.finish();
            cl_ulong best_ns = std::numeric_limits<cl_ulong>::max();
            for(int r=0;r<5;++r){ cl_ulong t=jc::runAndTimeKernel(k,queue,global,local);
                                  if(t<best_ns)best_ns=t; }
            double kernel_ms = best_ns/1e6;
            cout << " " << std::left << std::setw(13) << name << " | " << std::right << std::setw(3) << ls
                 << " | " << std::setw(9) << std::setprecision(3) << kernel_ms
                 << " |    -   |     -     |  - "
                 << " | " << std::setw(7) << std::setprecision(2) << gflops(N,best_ns/1e9)
                 << " | " << std::setw(5) << gbs(N,best_ns/1e9) << " |   -  |   -\n";
            csv << name << "," << ls << "," << kernel_ms << ",,,-,"
                << gflops(N,best_ns/1e9) << "," << gbs(N,best_ns/1e9) << ",,\n";
        }
    }

    //the early-exit kernels. They share one global best number and
    // update it with atomic_min, so there is no full distances array to reduce
    void runAtomic(const char* name, const char* kname) {
        cl::Kernel k(program, kname);
        for (unsigned int ls : local_sizes) {
            k.setArg<cl::Buffer>(0, bufHA);
            k.setArg<cl::Buffer>(1, bufHB);
            k.setArg<cl::Buffer>(2, bufQA);
            k.setArg<cl::Buffer>(3, bufQB);
            k.setArg<cl::Buffer>(4, bufBest);
            k.setArg<cl_uint>(5, (cl_uint)N);
            k.setArg<cl_uint>(6, (cl_uint)M);
            cl::NDRange global((((numOffsets + ls -1)/ls))*ls), local(ls);

            cl_int initBits = 0x7FFFFFFF;   // start the best at the biggest int
            cl_ulong best_ns = std::numeric_limits<cl_ulong>::max();
            cl_int outBits = 0;
            for(int r=0;r<5;++r){
                queue.enqueueWriteBuffer(bufBest, CL_TRUE, 0, sizeof(cl_int), &initBits);
                cl_ulong t=jc::runAndTimeKernel(k,queue,global,local);
                if(t<best_ns)best_ns=t;
                queue.enqueueReadBuffer(bufBest, CL_TRUE, 0, sizeof(cl_int), &outBits);
            }
            float gmin = (float)outBits;
            bool ok = fabsf(gmin-refMin) < 1e-2f*(1.0f+fabsf(refMin));
            double kernel_ms = best_ns/1e6, spK = cpuNaiveSec/(best_ns/1e9);
            cout << " " << std::left << std::setw(13) << name << " | " << std::right << std::setw(3) << ls
                 << " | " << std::setw(9) << std::setprecision(3) << kernel_ms
                 << " |    -   | " << std::setw(9) << std::setprecision(1) << gmin
                 << " | " << (ok?" Y":" N")
                 << " | " << std::setw(7) << std::setprecision(2) << gflops(N,best_ns/1e9)
                 << " | " << std::setw(5) << gbs(N,best_ns/1e9)
                 << " | " << std::setw(4) << spK << " |   - \n";
            csv << name << "," << ls << "," << kernel_ms << ",," << gmin
                << "," << (ok?1:0) << "," << gflops(N,best_ns/1e9) << "," << gbs(N,best_ns/1e9)
                << "," << spK << ",\n";
        }
    }

private:
    // prints one line to the screen and writes one row to the CSV
    // (checks the answer, works out the speedups). Used by runDst and runVec2.
    void logRow(const char* name, unsigned int ls, double kernel_ms, double e2e_ms,
                float gmin, cl_ulong best_ns, bool /*solver*/) {
        bool ok = fabsf(gmin-refMin) < 1e-2f*(1.0f+fabsf(refMin));
        double spK = cpuNaiveSec/(best_ns/1e9), spE = cpuNaiveSec/(e2e_ms/1000.0);
        cout << " " << std::left << std::setw(13) << name << " | " << std::right << std::setw(3) << ls
             << " | " << std::setw(9) << std::setprecision(3) << kernel_ms
             << " | " << std::setw(6) << e2e_ms
             << " | " << std::setw(9) << std::setprecision(1) << gmin
             << " | " << (ok?" Y":" N")
             << " | " << std::setw(7) << std::setprecision(2) << gflops(N,best_ns/1e9)
             << " | " << std::setw(5) << gbs(N,best_ns/1e9)
             << " | " << std::setw(4) << spK << " | " << std::setw(4) << spE << "\n";
        csv << name << "," << ls << "," << kernel_ms << "," << e2e_ms << "," << gmin
            << "," << (ok?1:0) << "," << gflops(N,best_ns/1e9) << "," << gbs(N,best_ns/1e9)
            << "," << spK << "," << spE << "\n";
    }
};

} 
#endif