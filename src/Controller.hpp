#pragma once
#include <Arduino.h>
#include <WString.h>

#include "MessageJob.hpp"
#include "InputDevice.hpp"

enum ControllerState
{
    Idle,
    AwaitingReply,
};


class Controller {
    // A cached reply of one of the Setup menu's poll commands (:GH# :GL#
    // :GC# :GG#), keyed by the two letters after the colon. The menu seeds
    // its editors from these; the timestamp lets it notice a fresh reply.
    struct PollReply {
        const char* key;
        String reply;
        long time;
    };

    String _lastGX;
    long _lastGXTime = 0;
    String _lastXGM;
    String _lastFWVersion;  // :GVN# reply (the mount's firmware version), empty until answered
    PollReply _pollReplies[6] = {{"GH", "", 0}, {"GL", "", 0}, {"GC", "", 0}, {"GG", "", 0}, {"Gt", "", 0}, {"Gg", "", 0}};
    String _commandReply;
    ControllerState _status;
    IInputDevice* _inputDevice;

    int pollIndex(const char* key) const;  // -1 for an unknown key

public:
    Controller(IInputDevice* inputDevice);
    MessageJob* timeslice();
    void setReply(String reply);
    void setLastGX(String status, long timestamp);
    void setLastXGM(String hardwareInfo);
    void setLastFWVersion(String version) { _lastFWVersion = version; }
    void cachePollReply(const char* key, const String& reply, long timestamp);

    String getReply() const { return _commandReply; }
    String getLastGX() const { return _lastGX; }
    long getLastGXTime() const { return _lastGXTime; }
    // The mount's :XGM# hardware profile, cached for the menu's hardware
    // gating (MenuDefinition). Empty until the first reply.
    String getLastXGM() const { return _lastXGM; }
    // The mount's firmware version as :GVN# answered it ("v1.14.1#").
    String getLastFWVersion() const { return _lastFWVersion; }
    // Empty / 0 until the first reply to that poll; unknown keys too.
    String getPollReply(const char* key) const;
    long getPollReplyTime(const char* key) const;
};
