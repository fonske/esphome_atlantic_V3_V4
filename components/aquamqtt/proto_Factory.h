#ifndef MESSAGE_FACTORY_H
#define MESSAGE_FACTORY_H

#include <memory>

#include "proto_IEnergyMessage.h"
#include "proto_IHMIMessage.h"
#include "proto_IMainMessage.h"
#include "proto_MessageConstants.h"
#include "proto_legacy_ErrorMessage.h"
#include "proto_legacy_HMIMessage.h"
#include "proto_legacy_MainEnergyMessage.h"
#include "proto_legacy_MainStatusMessage.h"
#include "proto_next_ErrorMessage.h"
#include "proto_next_HMIMessage.h"
#include "proto_next_MainEnergyMessage.h"
#include "proto_next_MainStatusMessage.h"
#include "proto_odyssee_ErrorMessage.h"
#include "proto_odyssee_ExtraMessage.h"
#include "proto_odyssee_HMIMessage.h"
#include "proto_odyssee_MainEnergyMessage.h"
#include "proto_odyssee_MainStatusMessage.h"

namespace atlantic::message
{
class IExtraMessage;
class IErrorMessage;

inline std::unique_ptr<IHMIMessage>
        createHmiMessageFromBuffer(const ProtocolVersion version, uint8_t* buffer, uint8_t* previousBuffer = nullptr)
{
    std::unique_ptr<IHMIMessage> message;
    if (version == PROTOCOL_LEGACY)
    {
        message = std::make_unique<legacy::HMIMessage>(buffer, previousBuffer);
    }
    else if (version == PROTOCOL_ODYSSEE)
    {
        message = std::make_unique<odyssee::HMIMessage>(buffer, previousBuffer);
    }
    else
    {
        message = std::make_unique<next::HMIMessage>(buffer, previousBuffer);
    }

    return message;
}

inline std::unique_ptr<IMainMessage>
        createMainMessageFromBuffer(const ProtocolVersion version, uint8_t* buffer, uint8_t* previousBuffer = nullptr)
{
    std::unique_ptr<IMainMessage> message;
    if (version == PROTOCOL_NEXT)
    {
        message = std::make_unique<next::MainStatusMessage>(buffer, previousBuffer);
    }
    else if (version == PROTOCOL_ODYSSEE)
    {
        message = std::make_unique<odyssee::MainStatusMessage>(buffer, previousBuffer);
    }
    else
    {
        message = std::make_unique<legacy::MainStatusMessage>(buffer, previousBuffer);
    }
    return message;
}

inline std::unique_ptr<IEnergyMessage> createEnergyMessageFromBuffer(
        const ProtocolVersion version,
        uint8_t*              buffer,
        uint8_t*              previousBuffer = nullptr)
{
    std::unique_ptr<IEnergyMessage> message;
    if (version == PROTOCOL_NEXT)
    {
        message = std::make_unique<next::MainEnergyMessage>(buffer, previousBuffer);
    }
    else if (version == PROTOCOL_ODYSSEE)
    {
        message = std::make_unique<odyssee::MainEnergyMessage>(buffer, previousBuffer);
    }
    else
    {
        message = std::make_unique<legacy::MainEnergyMessage>(buffer, previousBuffer);
    }
    return message;
}

inline std::unique_ptr<IErrorMessage> createErrorMessageFromBuffer(const ProtocolVersion version, uint8_t* buffer)
{
    std::unique_ptr<IErrorMessage> message;
    if (version == PROTOCOL_NEXT)
    {
        message = std::make_unique<next::ErrorMessage>(buffer);
    }
    else if (version == PROTOCOL_ODYSSEE)
    {
        message = std::make_unique<odyssee::ErrorMessage>(buffer);
    }
    else
    {
        message = std::make_unique<legacy::ErrorMessage>(buffer);
    }

    return message;
}

inline std::unique_ptr<IExtraMessage>
        createExtraMessageFromBuffer(const ProtocolVersion version, uint8_t* buffer, uint8_t* previousBuffer = nullptr)
{
    std::unique_ptr<IExtraMessage> message = std::make_unique<odyssee::ExtraMessage>(buffer, previousBuffer);
    return message;
}

}  // namespace atlantic::message

#endif  // MESSAGE_FACTORY_H
