#include "benchmark_common.hpp"

namespace lab
{
namespace
{
enum class Transfer { CopyCtor, CopyAssign, CopyRepeat, MoveCtor, MoveAssign };

template<typename S, typename E>
void add_transfer(Catalog& catalog, Transfer op, std::size_t n, std::size_t sourceReserve,
                  std::size_t targetSize, std::size_t targetReserve, const char* scenario)
{
    using C = typename S::C;
    struct Fixture
    {
        std::optional<C> source;
        std::optional<C> target;
    };

    const bool constructor = op == Transfer::CopyCtor || op == Transfer::MoveCtor;
    const auto prepare = [=](Fixture& fixture)
    {
        C& source = fixture.source.emplace();
        source.reserve(sourceReserve);
        append<E>(source, n);
        if(!constructor)
        {
            C& target = fixture.target.emplace();
            target.reserve(targetReserve);
            append<E>(target, targetSize);
        }
    };

    Fixture layout;
    prepare(layout);
    const auto sourceMode = mode<S>(*layout.source);
    const auto targetMode = constructor ? std::string_view{} : mode<S>(*layout.target);
    const char* operation = "";
    switch(op)
    {
        case Transfer::CopyCtor: operation = "copy_construct"; break;
        case Transfer::CopyAssign: operation = "copy_assign"; break;
        case Transfer::CopyRepeat: operation = "copy_assign_repeat"; break;
        case Transfer::MoveCtor: operation = "move_construct"; break;
        case Transfer::MoveAssign: operation = "move_assign"; break;
    }
    const bool moving = op == Transfer::MoveCtor || op == Transfer::MoveAssign;
    const bool repeated = op == Transfer::CopyRepeat;
    const Case c{moving ? "E" : "D", operation, n, scenario, sourceMode, targetMode,
                 constructor ? "construct_destination" :
                 repeated ? "assign_steady_state" : "assign_including_old_target_cleanup"};
    const auto execute = [=](Fixture& fixture)
    {
        if constexpr(std::is_copy_constructible_v<typename E::T>)
        {
            if(op == Transfer::CopyCtor)
                fixture.target.emplace(*fixture.source);
            else if(op == Transfer::CopyAssign || op == Transfer::CopyRepeat)
                *fixture.target = *fixture.source;
        }
        if(op == Transfer::MoveCtor)
            fixture.target.emplace(std::move(*fixture.source));
        else if(op == Transfer::MoveAssign)
            *fixture.target = std::move(*fixture.source);
        observe(*fixture.target);
    };

    const auto verify = [=]
    {
        Fixture fixture;
        prepare(fixture);
        check<E>(*fixture.source, n);
        require(mode<S>(*fixture.source) == sourceMode, "source storage mode");
        if(!constructor)
        {
            check<E>(*fixture.target, targetSize);
            require(mode<S>(*fixture.target) == targetMode, "target storage mode");
            if(std::string_view(scenario) == "insufficient")
                require(fixture.target->capacity() < n, "insufficient target capacity");
            if(std::string_view(scenario) == "sufficient")
                require(fixture.target->capacity() >= n, "sufficient target capacity");
        }
        execute(fixture);
        check<E>(*fixture.target, n);
        if(!moving) check<E>(*fixture.source, n);
        if(repeated)
        {
            execute(fixture);
            check<E>(*fixture.target, n);
        }
    };

    auto run = [=](benchmark::State& state)
    {
        if(repeated)
        {
            Fixture fixture;
            prepare(fixture);
            execute(fixture);
            for(auto _ : state) execute(fixture);
            state.SetItemsProcessed(state.iterations());
        }
        else
        {
            batches<Fixture>(state, prepare, execute, [](Fixture& fixture)
            {
                fixture.target.reset();
                fixture.source.reset();
            });
        }
    };
    catalog.add<S, E>(c, repeated ? 1 : batchSize, run, verify);
}

template<typename E>
void transfer_grid(Catalog& catalog, bool dense)
{
    for_families<typename E::T>([&]<typename S>()
    {
        constexpr bool copy = std::is_copy_constructible_v<typename E::T>;
        if constexpr(copy)
        {
            for(auto n : {4, 64, 1024})
                if(dense || n != 1024) add_transfer<S, E>(catalog, Transfer::CopyCtor, n, n, 0, 0, "normal");
            for(auto n : {4, 64})
            {
                add_transfer<S, E>(catalog, Transfer::CopyAssign, n, n, 0, 0, "empty_target");
                add_transfer<S, E>(catalog, Transfer::CopyAssign, n, n, 2, n, "sufficient");
                add_transfer<S, E>(catalog, Transfer::CopyRepeat, n, n, 2, n, "primed_target");
            }
            add_transfer<S, E>(catalog, Transfer::CopyAssign, 64, 64, 2, 0, "insufficient");
            if constexpr(S::sbo)
            {
                add_transfer<S, E>(catalog, Transfer::CopyCtor, 4, 32, 0, 0, "small_heap_source");
                add_transfer<S, E>(catalog, Transfer::CopyAssign, 4, 32, 2, 0, "small_heap_source");
                add_transfer<S, E>(catalog, Transfer::CopyAssign, 4, 4, 2, 32, "heap_target");
            }
        }

        for(auto n : {0, 4, 64, 1024})
            if(dense || n != 1024) add_transfer<S, E>(catalog, Transfer::MoveCtor, n, n, 0, 0, "normal");
        for(auto n : {0, 4, 64})
        {
            add_transfer<S, E>(catalog, Transfer::MoveAssign, n, n, 0, 0, "empty_target");
            add_transfer<S, E>(catalog, Transfer::MoveAssign, n, n, 2, 0, "nonempty_target");
            if constexpr(S::sbo)
                if(n != 0) add_transfer<S, E>(catalog, Transfer::MoveAssign, n, n, 2, 32, "heap_target");
        }
        if constexpr(S::sbo)
            add_transfer<S, E>(catalog, Transfer::MoveAssign, 4, 32, 2, 0, "small_heap_source");
    });
}
}

void register_transfer(Catalog& catalog)
{
    transfer_grid<Int>(catalog, true);
    transfer_grid<B64>(catalog, true);
    transfer_grid<LongString>(catalog, false);
    transfer_grid<Unique>(catalog, false);
}
}
