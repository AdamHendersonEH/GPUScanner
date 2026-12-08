//Include required libraries
#include <iostream>
#include <CL/cl.h>
#include <vector>
#include <yara.h>

//YARA callback function for when rule matches
int yaraCallback(YR_SCAN_CONTEXT* context, int message,
                 void* messageData, void* userData)
{
    if (message == CALLBACK_MSG_RULE_MATCHING)
    {
        YR_RULE* rule = static_cast<YR_RULE*>(messageData);
        std::cout << "YARA match: " << rule->identifier << '\n';
        *static_cast<int*>(userData) += 1;
    }
    return CALLBACK_CONTINUE;
}

//main function
int main()
{
    //Enumerate OpenCL platforms
    cl_uint platformCount = 0;

    cl_int result = clGetPlatformIDs(
        0, nullptr, &platformCount
    );

    //Error checking
    if (result != CL_SUCCESS || platformCount == 0)
    {
        std::cout << "No OpenCL platforms found.\n";
        return 1;
    }

    //Print result
    std::cout << "OpenCL platforms found: " << platformCount << '\n';

    //Get platform information and IDs
    std::vector<cl_platform_id>platforms(platformCount);
    clGetPlatformIDs(platformCount, platforms.data(), nullptr);
    
    //Setup device ID
    cl_device_id device_id = nullptr;

    //Obtain and print platform information to user
    for (cl_uint i = 0; i < platformCount; ++i){
        char platformName[256] = {};
        clGetPlatformInfo(
            platforms[i],
            CL_PLATFORM_NAME,
            sizeof(platformName),
            platformName,
            nullptr
        );
        std::cout << "Platform: " << platformName << '\n';
    }

    
    //Setup device count
    cl_uint deviceCount = 0;

    //Get device IDs only when devices are GPU's
    result = clGetDeviceIDs(
        platforms[0],
        CL_DEVICE_TYPE_GPU,
        0,
        nullptr,
        &deviceCount
    );

    //Error checking
    if (result != CL_SUCCESS || deviceCount == 0)
    {
        std::cout << "No OpenCL GPU devices found.\n";
        return 1;
    }

    //Get device IDs and information only when devices are GPU's
    cl_device_id device;
    clGetDeviceIDs(
        platforms[0],
        CL_DEVICE_TYPE_GPU,
        1,
        &device,
        nullptr
    );

    //print device count to user
    std::cout << "Device count: " << deviceCount << '\n';

    //Get device info and print to user
    for (cl_uint i = 0; i < deviceCount; ++i)
    {
        char deviceName[256] = {};
        clGetDeviceInfo(
            device,
            CL_DEVICE_NAME,
            sizeof(deviceName),
            deviceName,
            nullptr
        );
        std::cout << "Device: " << deviceName << '\n';
    }

    //setup SVM count
    cl_device_svm_capabilities svmCapabilities = 0;

    //Get SVM compatiblity from device info
    clGetDeviceInfo(
        device,
        CL_DEVICE_SVM_CAPABILITIES,
        sizeof(svmCapabilities),
        &svmCapabilities,
        nullptr
    );

    //Print result of compatibility check
    if (svmCapabilities == 0)
    {
        std::cout << "SVM not supported on this device.\n";
    }
    else
    {
        std::cout << "SVM supported on this device.\n";
    }

    //Create context for OpenCL buffers
    cl_context context = clCreateContext(
        nullptr,
        1,
        &device,
        nullptr,
        nullptr,
        &result
    );
    
    //Error checking
    if (context == nullptr)
    {
        std::cout << "Failed to create OpenCL context.\n";
        return 1;
    }
    else
    {
        std::cout << "OpenCL context created successfully.\n";
    }

    //Set size of vector and buffer size statically for testing
    constexpr size_t N = 5;
    constexpr size_t bufferSize = N * sizeof(int);

    //Create buffer using context and buffer size
    cl_mem buffer = clCreateBuffer(
        context,
        CL_MEM_READ_WRITE,
        bufferSize,
        nullptr,
        &result
    );

    //Error checking
    if (buffer == nullptr)
    {
        std::cout << "Failed to create OpenCL buffer.\n";
        clReleaseContext(context);
        return 1;
    }
    else
    {
        std::cout << "OpenCL buffer created successfully.\n";
    }

    //Create vectors for writing to GPU and Reading from GPU
    std::vector<int> A(N), rA(N);

    //Take in values for cector to be written to GPU
    for (int i = 0; i < N; ++i)
    {
        std::cout << "Enter value for A[" << i << "]: ";
        std::cin >> A[i];
    }
    
    //Create queue for buffers to be written
    cl_command_queue queue = clCreateCommandQueue(
        context,
        device,
        0,
        &result
    );

    //Error checking
    if (queue == nullptr)
    {
        std::cout << "Failed to create OpenCL command queue.\n";
        clReleaseMemObject(buffer);
        clReleaseContext(context);
        return 1;
    }
    else
    {
        std::cout << "OpenCL command queue created successfully.\n";
    }

    //Write information in buffer to GPU
    clEnqueueWriteBuffer(queue, buffer, CL_TRUE, 0, bufferSize, A.data(), 0, nullptr, nullptr);

    //Read information from buffer in GPU
    clEnqueueReadBuffer(queue, buffer, CL_TRUE, 0, bufferSize, rA.data(), 0, nullptr, nullptr);

    //Finish Queue
    clFinish(queue);

    //Output buffer contents
    std::cout << "Buffer contents: ";
    for (int i =0; i < N; ++i){
        std::cout << rA[i] << " ";
    }
    std::cout << std::endl;

    //Define YARA test rule
    const char* detect_1234 = R"(
    rule contains_1234
    {
    strings:
        $a = { D2 04 00 00 }
    condition:
        $a
    }
    )";

    //Error checking for YARA initialisation
    if (yr_initialize() != ERROR_SUCCESS)
    {
        std::cerr << "Failed to initialize YARA." << std::endl;
        return 1;
    }

    //Define YARA compiler and rules
    YR_COMPILER* compiler = nullptr;
    YR_RULES* rules = nullptr;

    //Create compler and error check
    if (yr_compiler_create(&compiler) != ERROR_SUCCESS)
    {
        std::cerr << "Failed to create YARA compiler." << std::endl;
        yr_finalize();
        return 1;
    }

    //Add string to compiler and error check
    if (yr_compiler_add_string(compiler, detect_1234, nullptr) != ERROR_SUCCESS)
    {
        std::cerr << "Failed to add string to YARA compiler." << std::endl;
        yr_compiler_destroy(compiler);
        yr_finalize();
        return 1;
    }

    //Get rules for YARA compiler
    yr_compiler_get_rules(compiler, &rules);

    //set matches variable
    int matches = 0;

    //Scan data from buffer using YARA rules
    int scan_result = yr_rules_scan_mem(rules, reinterpret_cast<const uint8_t*>(rA.data()), bufferSize, 0, yaraCallback, &matches, 1000);

    //Output result if no match
    if (matches < 1)
    {
        std::cout << "No YARA matches found." << std::endl;
    }

    //Error checking
    if (scan_result == ERROR_SUCCESS)
    {
        std::cout << "YARA scan completed successfully." << std::endl;
    }
    else
    {
        std::cerr << "YARA scan failed with error code: " << scan_result << std::endl;
    }

    //Cleanup
    yr_rules_destroy(rules);
    yr_compiler_destroy(compiler);
    yr_finalize();

    clReleaseMemObject(buffer);
    clReleaseCommandQueue(queue);
    clReleaseContext(context);

    return 0;
}