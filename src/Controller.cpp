#include <Arduino.h>
#include <WString.h>
#include <string.h>

#include "Configuration.hpp"
#include "MessageJob.hpp"
#include "Controller.hpp"

Controller::Controller(IInputDevice* inputDevice)
{
    _inputDevice = inputDevice;
    _status = ControllerState::Idle;
}

MessageJob* Controller::timeslice()
{
    _inputDevice->timeSlice();
    
    MessageJob* job = nullptr;
    switch (_status) {
        case ControllerState::Idle:
            {
                // Send command
                // create job
                // if reply needed:  _status=ControllerState::AwaitingReply;
            }
            break;
        case ControllerState::AwaitingReply:
            {
                if (!_commandReply.length() == 0) {

                    // Process the reply

                    _commandReply = "";
                    _status = ControllerState::Idle;
                }
            }
            break;
    }
    return job;
}

void Controller::setLastGX(String lastGXReply, long timestamp) {
    _lastGX = lastGXReply;
    _lastGXTime = timestamp;
}

void Controller::setLastXGM(String hardwareInfo) {
    _lastXGM = hardwareInfo;
}

int Controller::pollIndex(const char* key) const {
    if (key == nullptr) {
        return -1;
    }
    for (int i = 0; i < 6; i++) {
        if (strcmp(_pollReplies[i].key, key) == 0) {
            return i;
        }
    }
    return -1;
}

void Controller::cachePollReply(const char* key, const String& reply, long timestamp) {
    const int i = pollIndex(key);
    if (i >= 0) {
        _pollReplies[i].reply = reply;
        _pollReplies[i].time = timestamp;
    }
}

String Controller::getPollReply(const char* key) const {
    const int i = pollIndex(key);
    return i >= 0 ? _pollReplies[i].reply : String("");
}

long Controller::getPollReplyTime(const char* key) const {
    const int i = pollIndex(key);
    return i >= 0 ? _pollReplies[i].time : 0;
}

void Controller::setReply(String reply)
{
    _commandReply = reply;
}
