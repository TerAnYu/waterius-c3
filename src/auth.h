#ifndef AUTH_H
#define AUTH_H

#include <Arduino.h>
#include "config.h"

#define SESSION_TIMEOUT_MS 3600000  // 1 hour

class AuthManager {
public:
    AuthManager();
    void begin();

    bool login(const char* login, const char* password, char* session_id_out, size_t session_id_len);
    void logout(const char* session_id);
    bool validateSession(const char* session_id) const;
    bool isAuthRequired() const;

    void changePassword(const char* new_password);
    void changeLogin(const char* new_login);

    static void sha256(const char* input, char* output);
    static void generateUUID(char* uuid);

private:
    SessionInfo sessions_[MAX_SESSIONS];

    int8_t findSession(const char* session_id) const;
    int8_t findFreeSession() const;
    void cleanupExpired();
};

extern AuthManager auth;

#endif
