#include "benchmark_common.hpp"

#include <fstream>
#include <string>

int main(int argc, char** argv)
{
    if(argc == 2 && std::string_view(argv[1]) == "--versions")
    {
        std::cout << "Google Benchmark " << LAB_BENCHMARK_VERSION << '\n'
                  << "LLVM " << LAB_LLVM_VERSION << '\n';
#ifdef __GLIBCXX__
        std::cout << "libstdc++ " << _GLIBCXX_RELEASE << " (" << __GLIBCXX__ << ")\n";
#elif defined(_LIBCPP_VERSION)
        std::cout << "libc++ " << _LIBCPP_VERSION << '\n';
#endif
        return 0;
    }

    const bool validate = argc == 3 && std::string_view(argv[1]) == "--validate";
    std::ofstream csv;
    if(validate)
    {
        csv.open(std::string(argv[2]) + "/catalog.csv");
        lab::require(csv.is_open(), "open catalog.csv");
        csv << "name,experiment,operation,container,element_type,element_size,string_length,"
               "inline_capacity,element_count,reserve_policy,source_mode,target_mode,timing_scope,batch\n";
    }

    lab::Catalog catalog{validate, csv};
    lab::register_append(catalog);
    lab::register_transfer(catalog);
    lab::register_read(catalog);
    if(validate)
    {
        lab::write_diagnostics(argv[2]);
        std::cout << "Validated " << catalog.count << " benchmark fixtures\n";
        return 0;
    }

    benchmark::Initialize(&argc, argv);
    if(benchmark::ReportUnrecognizedArguments(argc, argv)) return 2;
    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
}
