#include "EventBusAsync.h"

EventBusAsync::EventBusAsync(EventBusSync& syncBus) : syncBus_(syncBus)
{

}
