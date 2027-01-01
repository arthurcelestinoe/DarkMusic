// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include <expected>

namespace DarkMusic
{

struct Error {
    enum class Kind {
        Network, //!< transport failure (DNS, TLS, timeout, HTTP error)
        Parse, //!< the response did not have the expected shape
        Unplayable, //!< the service refused (age gate, region...)
        LoginRequired, //!< the service wants a signed-in user, or suspects a bot
        NoStreams, //!< the service answered but gave nothing we can play
        Config, //!< bad local configuration (client profiles, ...)
        Storage, //!< the local database failed
        Unsupported, //!< a file made by a newer version, which this one cannot read
    };

    Kind kind;
    QString message;
};

template<typename T>
using Result = std::expected<T, Error>;

inline std::unexpected<Error> fail(Error::Kind kind, const QString &message)
{
    return std::unexpected(Error{kind, message});
}

} // namespace DarkMusic
