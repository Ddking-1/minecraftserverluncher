// SPDX-License-Identifier: GPL-3.0-only
#include "CredentialRules.h"

namespace CredentialRules {

bool isValidUsername(const QString &username)
{
    if (username.size() < 3 || username.size() > 32)
        return false;
    for (const QChar &c : username) {
        const ushort code = c.unicode();
        const bool allowed = (code >= 'a' && code <= 'z')
            || (code >= 'A' && code <= 'Z')
            || (code >= '0' && code <= '9')
            || code == '-' || code == '_';
        if (!allowed)
            return false;
    }
    return true;
}

bool isValidPassword(const QString &password)
{
    return password.size() >= 8;
}

} // namespace CredentialRules
