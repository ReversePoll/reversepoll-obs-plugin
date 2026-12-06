# ReversePoll OBS API contract

The plugin client is isolated in `src/reversepoll-api.*`. The following
read endpoint is implemented in `ObsController` / `ObsQuestionsService`.
Isolated OBS action routes reuse `QuestionActionsService` and its ownership checks.

## Authentication

```http
Authorization: Bearer rp_obs_<64 lowercase hexadecimal characters>
Accept: application/json
```

Create/replace/revoke tokens at `/channel/obs` using the owner's authenticated,
CSRF-protected browser session. Plaintext is shown only on issuance, with no-store
headers. Only a SHA-512 hash and safe metadata are stored. One slot per channel
is enforced by a unique constraint; issuance/revocation serialize on a channel
row lock. Tokens expire after 90 days. Each HTTP request checks fresh database
state: expiry, revocation, owner status/deletion and current channel ownership.
OBS authentication is isolated from session authentication, ordinary API and MCP.
Session/MCP tokens are not accepted by OBS routes; OBS tokens cannot manage
tokens or access profile, payments, or settings. No MCP permissions changed.
Never log tokens. Use HTTPS except for trusted local development.

## Read endpoints

```http
GET /api/obs/questions?status=active
GET /api/obs/questions?status=answered&page=1
```

Both statuses support `page` (default 1), with 50 items and `has_more`.
Channel is derived from the token. Optional legacy `channel_id` must match it.
Channel ownership is checked before querying questions. Foreign/missing
channels return 404; anonymous requests return 401; invalid input returns 422.
Responses use `Cache-Control: no-store`. Active results exclude answered and
deleted questions and sort by boost score then creation time; answered results
sort by answer time. Snapshots read PostgreSQL with bounded pages for this beta;
it does not replace the web frontend's Redis-based ranking service.

Response:

```json
{
  "questions": [
    {
      "id": "uuid",
      "username": "viewer",
      "message": "Question text",
      "status": "new",
      "answer_text": null,
      "reactions": {"🔥": 3, "👍": 2},
      "created_at": "2026-11-22T12:00:00Z"
    }
  ],
  "page": 1,
  "channel_name": "owner-channel",
  "has_more": false
}
```

## Write endpoints

The plugin calls isolated actions with its OBS bearer token:

```text
POST  /api/obs/questions              { "message": "..." }
POST  /api/obs/questions/{id}/respond
POST  /api/obs/questions/{id}/unpick
POST  /api/obs/questions/{id}/answered
PATCH /api/obs/questions/{id}/answer   { "answer_text": "..." }
DELETE /api/obs/questions/{id}
```

Creation posts as the token owner to the token's channel; client-supplied channel,
user and message IDs cannot override this scope. The server generates a UUID.
Text is trimmed and must contain 1–4096 Unicode characters. The ordinary question
creation rules (channel availability, moderation, rate limits), cache updates,
notifications and broadcasts apply. Success returns `success`, `id` and `question`
(a full `type: message` realtime payload). The plugin applies this payload locally,
including replay over in-flight snapshots; a duplicate WS event is idempotent.
The composer retains text on failure and clears it only after confirmed success.
Sending is explicit, with no automatic retry of potentially persisted writes.

## Realtime

The client connects to `/connection/websocket` using WS/WSS matching the HTTP
origin. It uses Centrifugo's newline-delimited JSON protocol, connect command,
server-side subscription to `channel_name`, and application ping/pong. Like
the website's public viewers, it connects with guest data (`channelName`,
`guestId`, `userAgent`); the OBS credential is never sent over WebSocket.
This does not grant owner RPC privileges. Revocation of the OBS token is
detected on the next HTTP request, not on the public guest subscription.

No periodic question polling remains. Initial load discovers the authorized
channel name. A snapshot after subscription establishment closes the bootstrap
gap, and reconnects also resynchronize both pages. Reconnection uses 1–30 second
exponential backoff; unavailable realtime is reported without polling fallback.

`message` and `question:answered` carry the question data needed to insert/move
rows locally, including ISO `created_at`, `answered_at`, and `total_boost_score`.
`question:update`, `question:answer_update`, `question:pick_for_respond`,
`question:unpicked`, and `question:removed` patch/remove local rows by ID.
`boost_update.updates[id].ranking_score` updates the absolute boost score.
The loaded active page pins `picked_for_answer` rows above all other rows,
both on HTTP load and on realtime updates. Picked rows are ordered by creation
time DESC, regardless of weight. Unpicking restores normal ordering.
Otherwise the client ranks active rows by weight DESC, creation DESC, ID ASC,
where weight is reaction upvotes (👍 🔥 😂 ❤️) minus downvotes (👎 🗿 😡) plus
the boost score, as in the website's `Messages.vue`. Answered rows sort by
answer timestamp DESC, ID ASC, matching HTTP. HTTP itself returns boost order
(see Read endpoints), so the client re-ranks every snapshot. Duplicate
insert/move events replace rows by ID. Neither question events nor successful
writes trigger list GETs.
After HTTP confirms DELETE success, the client also removes the row locally
without waiting for WebSocket. This idempotent removal is replayed over in-flight
snapshots. Failed DELETE requests leave the row unchanged. Explicit reload shows
a loading indicator and replaces cached lists with the returned snapshots.

HTTP snapshots remain for bootstrap/subscription establishment, reconnect,
pagination, and explicit **Reload page**. Question events received during a
snapshot are replayed over its result (bounded journal; overflow reconnects).
No periodic polling or unknown-event HTTP fallback is used.

The client holds at most 50 rows per tab, not a full channel replica. New arrivals
are inserted on page 1, not arbitrary historical pages; loaded rows still receive
patches/removals there. If membership or boost ranking changes while pagination
is present, the page is marked `*`: exact boundaries and filling holes from
unloaded rows require an explicit reload. `has_more` is advisory until that
reload. This avoids silently refetching both lists on every channel event.
Reaction weight orders the loaded rows only: the server selects pages by boost
score, so reactions cannot pull in a row from an unloaded page.

`reaction_batch_update` carries `updates: {questionId: {emoji: absoluteCount}}`.
It replaces visible reaction counts locally, including `{}` to clear all badges,
without an HTTP request, and re-ranks the active rows by the weight above.
Updates received during a snapshot are reapplied so a stale in-flight response
does not overwrite them. Snapshots include initial reaction counts for active
and answered questions.

401/403 stop realtime and clear loaded questions. Redirects are not followed,
TLS validation is not bypassed, and stale HTTP replies are discarded on reconnect.
