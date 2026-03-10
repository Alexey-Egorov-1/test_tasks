#include <iostream>
#include <functional>
#include <unordered_map>
#include <typeindex>
#include <memory>
#include <vector>
#include <thread>
#include <mutex>
#include <queue>
#include <condition_variable>
#include <atomic>

class ICallbackHolder {
public:
    virtual ~ICallbackHolder() = default;
    virtual void execute(const void* event) = 0;
    virtual std::unique_ptr<ICallbackHolder> clone() const = 0;
};

template<typename Event>
class CallbackHolder : public ICallbackHolder {
private:
    std::function<void(const Event&)> callback;

public:
    explicit CallbackHolder(std::function<void(const Event&)> cb) : callback(std::move(cb)) {}

    void execute(const void* event) override {
        callback(*static_cast<const Event*>(event));
    }

    std::unique_ptr<ICallbackHolder> clone() const override {
        return std::make_unique<CallbackHolder<Event>>(callback);
    }
};

class SyncEventBus {
private:
    // Хранилище подписчиков: тип события -> вектор callback'ов
    std::unordered_map<std::type_index, std::vector<std::unique_ptr<ICallbackHolder>>> subscribers;

public:
    template<typename Event>
    void publish(const Event& event) {
        auto it = subscribers.find(typeid(Event));
        if (it != subscribers.end()) {
            for (const auto& callback : it->second) {
                callback->execute(&event);
            }
        }
    }

    template<typename Event>
    int subscribe(std::function<void(const Event&)> callback) {
        subscribers[typeid(Event)].push_back(std::make_unique<CallbackHolder<Event>>(std::move(callback)));
        return subscribers[typeid(Event)].size() - 1;
    }

    template<typename Event>
    bool unsubscribe(int subscription_id) {
        auto it = subscribers.find(typeid(Event));
        if (it != subscribers.end() && subscription_id >= 0 && subscription_id < it->second.size()) {
            it->second.erase(it->second.begin() + subscription_id);
            return true;
        }
        return false;
    }
};

class AsyncEventBus {
private:
    struct QueuedEvent {
        std::type_index type;
        std::shared_ptr<void> data;
        std::shared_ptr<ICallbackHolder> callback;
    };

    std::unordered_map<std::type_index, std::vector<std::shared_ptr<ICallbackHolder>>> subscribers;
    std::queue<QueuedEvent> eventQueue;
    std::mutex queueMutex;
    std::condition_variable queueCondVar;
    std::atomic<bool> running{true};
    std::thread dispatchThread;

    void processEvents() {
        while (running) {
            std::unique_lock<std::mutex> lock(queueMutex);
            queueCondVar.wait(lock, [this] { return !eventQueue.empty() || !running; });

            while (!eventQueue.empty() && running) {
                auto event = std::move(eventQueue.front());
                eventQueue.pop();
                lock.unlock();

                auto it = subscribers.find(event.type);
                if (it != subscribers.end()) {
                    for (const auto& callback : it->second) {
                        callback->execute(event.data.get());
                    }
                }
                
                lock.lock();
            }
        }
    }

public:
    AsyncEventBus() : dispatchThread(&AsyncEventBus::processEvents, this) {}

    ~AsyncEventBus() {
        running = false;
        queueCondVar.notify_one();
        if (dispatchThread.joinable()) {
            dispatchThread.join();
        }
    }

    template<typename Event>
    void publish(const Event& event) {
        auto eventPtr = std::make_shared<Event>(event);

        std::lock_guard<std::mutex> lock(queueMutex);
        eventQueue.push({
            typeid(Event),
            eventPtr,
            nullptr
        });
        queueCondVar.notify_one();
    }

    template<typename Event>
    int subscribe(std::function<void(const Event&)> callback) {
        auto cbHolder = std::make_shared<CallbackHolder<Event>>(std::move(callback));
        subscribers[typeid(Event)].push_back(cbHolder);
        return subscribers[typeid(Event)].size() - 1;
    }

    template<typename Event>
    bool unsubscribe(int subscription_id) {
        auto it = subscribers.find(typeid(Event));
        if (it != subscribers.end() && subscription_id >= 0 && subscription_id < it->second.size()) {
            it->second.erase(it->second.begin() + subscription_id);
            return true;
        }
        return false;
    }

    void dispatch() {
        std::lock_guard<std::mutex> lock(queueMutex);
        queueCondVar.notify_one();
    }
};

struct FileChangeEvent {
    enum ChangeType { CREATED, MODIFIED, DELETED };
    ChangeType type;
    std::string fileName;

    // debug print
    friend std::ostream& operator<<(std::ostream& os, const FileChangeEvent& e) {
        static const char* typeStr[] = {"CREATED", "MODIFIED", "DELETED"};
        return os << "FileChangeEvent{" << typeStr[e.type] << ", " << e.fileName << "}";
    }
};

struct MarketTradeEvent {
    int securityId;
    double price;
    int quantity;

    // debug print
    friend std::ostream& operator<<(std::ostream& os, const MarketTradeEvent& e) {
        return os << "MarketTradeEvent{id=" << e.securityId 
                  << ", price=" << e.price 
                  << ", quantity=" << e.quantity << "}";
    }
};

int main() {
    std::cout << "=== Testing SyncEventBus ===\n";
    SyncEventBus syncBus;

    // Подписка на FileChangeEvent
    int fileSubId = syncBus.subscribe<FileChangeEvent>(
        [](const FileChangeEvent& e) {
            std::cout << "Sync subscriber 1: " << e << "\n";
        }
    );

    // Ещё один подписчик на FileChangeEvent
    syncBus.subscribe<FileChangeEvent>(
        [](const FileChangeEvent& e) {
            std::cout << "Sync subscriber 2: " << e << "\n";
        }
    );

    // Подписка на MarketTradeEvent
    syncBus.subscribe<MarketTradeEvent>(
        [](const MarketTradeEvent& e) {
            std::cout << "Sync trade subscriber: " << e << "\n";
        }
    );

    // Публикация событий
    std::cout << "Publishing events synchronously:\n";
    syncBus.publish(FileChangeEvent{FileChangeEvent::CREATED, "test.txt"});
    syncBus.publish(MarketTradeEvent{1001, 150.50, 10});

    // Отписка первого подписчика
    syncBus.unsubscribe<FileChangeEvent>(fileSubId);
    std::cout << "\nAfter unsubscribing first file subscriber:\n";
    syncBus.publish(FileChangeEvent{FileChangeEvent::MODIFIED, "test.txt"});

    std::cout << "\n=== Testing AsyncEventBus ===\n";
    AsyncEventBus asyncBus;

    // Подписка на события
    asyncBus.subscribe<FileChangeEvent>(
        [](const FileChangeEvent& e) {
            std::cout << "Async file subscriber: " << e << " (thread: " 
                      << std::this_thread::get_id() << ")\n";
        }
    );

    asyncBus.subscribe<MarketTradeEvent>(
        [](const MarketTradeEvent& e) {
            std::cout << "Async trade subscriber: " << e << " (thread: " 
                      << std::this_thread::get_id() << ")\n";
        }
    );

    std::cout << "Publishing events asynchronously (main thread: " 
              << std::this_thread::get_id() << ")\n";

    asyncBus.publish(FileChangeEvent{FileChangeEvent::DELETED, "old.txt"});
    asyncBus.publish(MarketTradeEvent{1002, 200.75, 5});

    // Даём время на обработку асинхронных событий
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Принудительная диспетчеризация
    asyncBus.dispatch();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    return 0;
}