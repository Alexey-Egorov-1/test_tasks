#include "safe_cout.hpp"
#include "bus_tests.hpp"


int main() {
    using namespace event_bus::tests;
    safe_cout() << "Event Bus Library Tests" << endl;

    try {
        testSyncBus();
        testAsyncBusThreaded();
        testAsyncBusManual();
        testExceptionHandling();
        testNodiscardWarning();
        testSyncBusDestroyedBeforeHandle();
        testAsyncBusDestroyedBeforeHandle();
        testHandleDestroyedNormally();
        testSubscribeDuringCallback();
        testPublishDuringCallback();
        testMoveOnlyEvent();
        testMultipleUnsubscribe();
        testConcurrentStress();

        safe_cout() << "\nAll Tests Completed" << endl;

    } catch (const std::exception& e) {
        safe_cerr() << "Unexpected exception: " << e.what() << endl;
        return 1;
    }

    return 0;
}