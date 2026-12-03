#pragma once
#include <Arduino.h>
#include <WString.h>

#include "MessageJob.hpp"
#include "Serial.hpp"
#include "Controller.hpp"
#include "Utility.hpp"

// Maximum time to wait for a mount reply once it has started to arrive.
const unsigned long REPLY_TIMEOUT_MS = 2000;

// How long to wait when the mount has not sent a single byte. A mount that
// answers does so within about 120 ms, so a command it does not implement -
// or answers with nothing - must not cost the full timeout.
const unsigned long NO_ANSWER_SILENCE_MS = 300;

// The Setup menu's poll commands and the cache key (two letters) their
// replies are stored under: :XGH# hour angle (an X-family command in this
// firmware - :GH# is not implemented and draws no reply at all), :GL#
// local time, :GC# date, :GG# UTC offset, :Gt# latitude, :Gg# longitude.
// Returns nullptr for anything else - note :GM# is the site name, not a time.
inline const char* pollKeyFor(const String& command)
{
    if (command.startsWith(":XGH")) return "GH";
    if (command.startsWith(":GL")) return "GL";
    if (command.startsWith(":GC")) return "GC";
    if (command.startsWith(":GG")) return "GG";
    if (command.startsWith(":Gt")) return "Gt";
    if (command.startsWith(":Gg")) return "Gg";
    return nullptr;
}

// Sanity checks for cached handshake replies so a late reply from a
// timed-out command cannot poison another command's cache slot.
// :GVN# answers e.g. "v1.14.1#" (optional 'v'/'V', digits and dots, optional '#').
inline bool isValidFWVersionReply(const String& reply)
{
    const char* p = reply.c_str();
    if (*p == 'v' || *p == 'V') p++;
    bool hasDigit = false;
    bool hasDot = false;
    int len = 0;
    while (*p != '\0' && *p != '#')
    {
        if (*p >= '0' && *p <= '9')
        {
            hasDigit = true;
        }
        else if (*p == '.')
        {
            hasDot = true;
        }
        else
        {
            return false;
        }
        if (++len > 16) return false;
        p++;
    }
    return hasDigit && hasDot && (*p == '\0' || (*p == '#' && *(p + 1) == '\0'));
}

// :XGM# answers the hardware profile (comma-separated fields including
// pipe-delimited stepper descriptors like "Mega,NEMA|16|3600,...#").
inline bool isValidXgmReply(const String& reply)
{
    return reply.indexOf(',') >= 0 && reply.indexOf('|') >= 0;
}

// Sees every command a PC client sends through the HC to the mount, as it
// goes out. The Setup menu uses it to remember what a client pushed
// (:St :Sg :SL :SC :SG - see applyClientSetupCommand).
class ClientCommandObserver
{
public:
    virtual ~ClientCommandObserver() {}
    virtual void onClientCommand(const String& command) = 0;
};

// Processes queued MessageJobs against the mount: one job in flight at a
// time; replies are routed back to the job's source (client serial or the
// controller). Extracted from main.cpp's loop() so it can be unit-tested.
class JobPipeline
{
public:
    JobPipeline(ISerial* mountSerial, Controller* controller)
    {
        _mountSerial = mountSerial;
        _controller = controller;
        _clientObserver = nullptr;
        _currentState = AppState::AppIdle;
        _activeJob = nullptr;
    }

    ~JobPipeline()
    {
        delete _activeJob;
    }

    void setClientCommandObserver(ClientCommandObserver* observer) { _clientObserver = observer; }

    // One non-blocking iteration of the job pump.
    void tick(JobQueue& jobQueue)
    {
        switch (_currentState)
        {
            case AppState::AppIdle:
                {
                    // Discard any mount bytes that arrived while no job was
                    // awaiting (late replies to timed-out jobs, or
                    // unsolicited output): leaving them in the buffer would
                    // let the next job misread them as its own reply.
                    while (_mountSerial->available() > 0)
                    {
                        char stale = 0;
                        _mountSerial->read(&stale, 1);
                        LOG(DEBUG_MOUNT, "[Idle] Discarding stale mount byte while idle.");
                    }

                    if (jobQueue.hasJob())
                    {
                        _activeJob = jobQueue.dequeue();
                        LOG(DEBUG_JOBS, "[Idle] Processing job: [%s]", _activeJob->getCommand().c_str());
                        if (_activeJob->getSource() == JobSource::FromClient && _clientObserver != nullptr)
                        {
                            _clientObserver->onClientCommand(_activeJob->getCommand());
                        }
                        _mountSerial->write(_activeJob->getCommand().c_str());
                        if (_activeJob->getCommandType() == CommandType::NoReply)
                        {
                            // Fire-and-forget: no reply will come, so finish
                            // the job immediately instead of wedging the
                            // pipeline waiting for one.
                            finishJob(true);
                        }
                        else
                        {
                            _awaitSince = millis();
                            _replyStarted = false;
                            _currentState = AppState::AwaitingCommandReply;
                        }
                    }
                }
                break;

            case AppState::AwaitingCommandReply:
                {
                    String reply = processSerialFromMount(_activeJob, _mountSerial, &_replyStarted);
                    if (reply.length() > 0)
                    {
                        // Cache status replies for both sources so the idle
                        // status screen stays fresh whether a client polled
                        // or we did (StatusRefresher).
                        if (_activeJob->getCommand().startsWith(":GX"))
                        {
                            _controller->setLastGX(reply, millis());
                        }
                        // Cache the hardware profile for both sources so the
                        // menu's hardware gating (MenuDefinition) rebuilds
                        // when the mount answers.
                        else if (_activeJob->getCommand().startsWith(":XGM"))
                        {
                            if (isValidXgmReply(reply))
                            {
                                _controller->setLastXGM(reply);
                            }
                        }
                        // Cache the mount's firmware version for the idle screen.
                        else if (_activeJob->getCommand().startsWith(":GVN"))
                        {
                            if (isValidFWVersionReply(reply))
                            {
                                _controller->setLastFWVersion(reply);
                            }
                        }
                        else if (pollKeyFor(_activeJob->getCommand()) != nullptr)
                        {
                            _controller->cachePollReply(pollKeyFor(_activeJob->getCommand()), reply, millis());
                        }

                        if (_activeJob->getSource() == JobSource::FromClient)
                        {
                            LOG(DEBUG_JOBS, "[AwaitReply] Received reply [%s], sending to client.", reply.c_str());
                            Serial.print(reply);
                        }
                        else if (_activeJob->getSource() == JobSource::FromController)
                        {
                            LOG(DEBUG_JOBS, "[AwaitReply] Received reply [%s], sending to controller.", reply.c_str());
                            _controller->setReply(reply);
                        }
                        finishJob(false);
                    }
                    else if (millis() - _awaitSince > (_replyStarted ? REPLY_TIMEOUT_MS : NO_ANSWER_SILENCE_MS))
                    {
                        // Mount silent or disconnected: drop the job so the
                        // pipeline keeps serving later jobs. Whatever arrived
                        // of an unfinished reply is dropped with it.
                        LOG(DEBUG_JOBS, "[AwaitReply] Timed out waiting for reply to [%s].", _activeJob->getCommand().c_str());
                        discardPartialReply();
                        finishJob(true);
                    }
                }
                break;
        }
    }

private:
    enum AppState
    {
        AppIdle,
        AwaitingCommandReply,
    };

    // Completes the active job. An empty reply signals "job finished, no
    // reply" to controller-sourced jobs.
    void finishJob(bool withoutReply)
    {
        if (withoutReply && _activeJob->getSource() == JobSource::FromController)
        {
            _controller->setReply("");
        }
        delete _activeJob;
        _activeJob = nullptr;
        _currentState = AppState::AppIdle;
    }

    ISerial* _mountSerial;
    ClientCommandObserver* _clientObserver;
    Controller* _controller;
    AppState _currentState;
    MessageJob* _activeJob;
    unsigned long _awaitSince = 0;
    bool _replyStarted = false;  // the mount has sent at least one byte for the job in flight
};
