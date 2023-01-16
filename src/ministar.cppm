// Experimental module interface, only built with -DMINISTAR_MODULE=ON.
// The headers stay the primary way to use ministar.

module;

#include <ministar/core/future.hh>
#include <ministar/core/loop.hh>
#include <ministar/core/reactor.hh>
#include <ministar/core/sleep.hh>
#include <ministar/core/smp.hh>

export module ministar;

export namespace ministar {
using ministar::future;
using ministar::promise;
using ministar::make_ready_future;
using ministar::make_exception_future;
using ministar::repeat;
using ministar::stop_iteration;
using ministar::sleep;
using ministar::smp;
using ministar::engine;
using ministar::this_shard_id;
}
