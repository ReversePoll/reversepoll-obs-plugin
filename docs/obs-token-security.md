# OBS token security and deployment

## Boundary

`obs` middleware accepts only dedicated bearer tokens and attaches an
`ObsConnection` request attribute. It never authenticates a general session.
Ordinary API, MCP, and CSRF-protected management routes do not use this middleware.
Question mutations check channel and status before entering the shared action
service. This service preserves the existing cache, ranking, notification and
broadcast effects used by the web controller.
Creation derives both the author and channel exclusively from `ObsConnection`,
generates a server-side UUID, and uses the same channel availability, moderation
and rate-limit rules as website creation. It cannot post to another channel.

## Lifecycle

One row per channel is a deliberate v1 simplification. Rotation overwrites its
hash, so old tokens cannot be recovered or reused. Management operations serialize
on a channel row lock and a unique channel constraint prevents duplicate slots.
This design does not retain token issuance history or support multiple devices
with independent revocation. SHA-512 hashes protect random 256-bit secrets.
Safe identifiers are independently generated and are not parts of the secret.

Every request checks live SQL state, including ownership, expiration, revocation,
and owner status/deletion. An already authorized in-flight request may finish
after revocation. Public WS subscriptions are not forcibly disconnected; denial
of the next HTTP request clears the plugin. Private WS authorization is deferred.

## Deployment

Apply `20261122.164556_0_0_default_create_obs_access_tokens.php`, reload HTTP
workers, update the plugin, then issue a token at `/channel/obs`. Old session-token
plugin builds no longer authenticate OBS snapshots. The migration was isolated
from unrelated differences reported by the schema generator; do not apply those
differences as part of this feature.

Do not log request Authorization headers, response bodies from token issuance,
or SQL bind parameters containing credentials/hashes. Check reverse-proxy, error
reporting and tracing settings before deployment. Use HTTPS. The plugin never
stores plaintext tokens in OBS settings or the preference INI. Optional remembered
tokens use Windows Credential Manager or Linux Secret Service via `secret-tool`;
failure never falls back to plaintext storage. Token lookup is scoped by the
saved API URL; edited URLs do not automatically receive a remembered credential.
Disconnect disables startup connection; forgetting removes the saved credential.
Browser plaintext responses use
no-store and the secret is removed from the DOM on closing its display/pagehide.

## Tests

```bash
vendor/bin/phpunit tests/Unit/ObsQuestionsServiceTest.php tests/Feature/Controller/ObsControllerTest.php
DB_CONNECTION=pgsql DB_LOG_QUERY_PARAMETERS=false vendor/bin/phpunit tests/Feature/ObsTokenServiceTest.php
ctest --test-dir /tmp/opencode/reversepoll-obs-linux --output-on-failure
```

The PostgreSQL integration test creates isolated fixtures in a rolled-back
transaction. It is skipped under the default SQLite test configuration.
Manual acceptance must include management-page creation, replacement, revocation,
CSRF behavior, clipboard behavior, and all five author actions in OBS.
