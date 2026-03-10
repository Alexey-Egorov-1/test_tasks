#pragma once

class Event {
public:
    virtual ~Event() = default;
    virtual const char* getType() const { return "Event"; }
};

class NumberEvent : public Event {
public:
    int value;
    
    NumberEvent(int v) : value(v) {}
    const char* getType() const override { return "NumberEvent"; }
};

class MessageEvent : public Event {
public:
    std::string message;
    
    MessageEvent(const std::string& msg) : message(msg) {}
    const char* getType() const override { return "MessageEvent"; }
};
