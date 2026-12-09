#pragma once
#include <Arduino.h>
#include <Preferences.h>

// Standings — the persistent name → wins table of the current event
// (CONTEXT.md). One NVS blob, rewritten at each game end: power-cut safe by
// design (a mid-party battery swap cannot corrupt it), no reset UI — wiping
// storage is the event boundary. Names are the identity: matched
// case-insensitively after trimming, alphanumeric only (the LCD font can't
// render more), first-seen casing kept for display.
//
// Storage choice record (settled 2026-12-09): NVS over the TF card — the
// standings are the highest-stakes data on the device and this project loses
// power abruptly as a lifestyle (powerbank auto-off, VBUS-jumper pulls).
// The 20 KB nvs partition of default_16MB.csv holds this trivially.
// Everything below is public API of the namespace (header-only project:
// main.cpp is the only TU).

namespace standings
{
  constexpr uint8_t NAME_LEN = 5;     // chars entered on the phone
  constexpr uint8_t MAX_PLAYERS = 32; // blob = 1 + MAX_PLAYERS * (NAME_LEN+1)

  struct Entry
  {
    char name[NAME_LEN + 1];
    uint8_t wins;
  };

  Entry players[MAX_PLAYERS];
  uint8_t count = 0;

  inline uint8_t normalize(const char *in, char *out)
  {
    uint8_t n = 0;
    for (const char *p = in; *p && n < NAME_LEN; p++)
    {
      char c = *p;
      if (isalnum((unsigned char)c))
        out[n++] = c;
    }
    out[n] = 0;
    return n;
  }

  // The standings as one line "MAX:3,ANN:1" (names are alphanumeric, so the
  // delimiters are safe); arena prepends "D <count>".
  inline size_t format(char *buf, size_t n)
  {
    size_t used = 0;
    for (uint8_t i = 0; i < count; i++)
    {
      int w = snprintf(buf + used, n - used, "%s:%u%s",
                       players[i].name, players[i].wins,
                       i + 1 < count ? "," : "");
      if (w < 0 || (size_t)w >= n - used)
        break;
      used += w;
    }
    return used;
  }

  // Top n by wins; ties keep join order (strict > in the selection pass).
  inline uint8_t top(Entry *out, uint8_t n)
  {
    uint8_t m = count < n ? count : n;
    for (uint8_t i = 0; i < m; i++)
      out[i] = players[i];
    for (uint8_t i = 0; i < m; i++)
      for (uint8_t j = i + 1; j < m; j++)
        if (out[j].wins > out[i].wins)
        {
          Entry t = out[i];
          out[i] = out[j];
          out[j] = t;
        }
    return m;
  }

  Preferences prefs;

  inline void save()
  {
    uint8_t blob[1 + MAX_PLAYERS * (NAME_LEN + 1)];
    blob[0] = count;
    for (uint8_t i = 0; i < count; i++)
    {
      uint8_t *row = blob + 1 + i * (NAME_LEN + 1);
      memset(row, ' ', NAME_LEN);
      size_t len = strlen(players[i].name);
      memcpy(row, players[i].name, len > NAME_LEN ? NAME_LEN : len);
      row[NAME_LEN] = players[i].wins;
    }
    // Bounded write: the NVS commit blocks the loop ~ms — one frame at game
    // end, never mid-match.
    prefs.putBytes("standings", blob, 1 + count * (NAME_LEN + 1));
  }

  inline void begin()
  {
    static bool loaded = false;
    if (loaded)
      return;
    loaded = true;
    prefs.begin("arena", false);
    if (prefs.isKey("standings"))
    {
      size_t len = prefs.getBytesLength("standings");
      if (len >= 1 && len <= 1u + MAX_PLAYERS * (NAME_LEN + 1))
      {
        uint8_t blob[1 + MAX_PLAYERS * (NAME_LEN + 1)];
        prefs.getBytes("standings", blob, len);
        count = blob[0] > MAX_PLAYERS ? MAX_PLAYERS : blob[0];
        for (uint8_t i = 0; i < count; i++)
        {
          const uint8_t *row = blob + 1 + i * (NAME_LEN + 1);
          uint8_t n = 0;
          for (uint8_t j = 0; j < NAME_LEN && row[j] != ' ' && row[j] != 0; j++)
            players[i].name[n++] = (char)row[j];
          players[i].name[n] = 0;
          players[i].wins = row[NAME_LEN];
        }
      }
    }
    else
    {
      count = 0;
      save(); // create the key so the first boot already has a table
    }
    Serial.printf("[standings] loaded %u player(s)\n", count);
  }

  // +1 for a game's winner; creates the player on first win. Returns the
  // (normalized) name the point landed on, or nullptr if it was dropped.
  inline const char *addWin(const char *rawName)
  {
    char name[NAME_LEN + 1];
    if (normalize(rawName, name) == 0)
      return nullptr;
    for (uint8_t i = 0; i < count; i++)
      if (strcasecmp(players[i].name, name) == 0)
      {
        if (players[i].wins < 255)
          players[i].wins++;
        save();
        return players[i].name;
      }
    if (count >= MAX_PLAYERS)
    {
      Serial.println("[standings] table full — point not recorded");
      return nullptr;
    }
    strcpy(players[count].name, name);
    players[count].wins = 1;
    count++;
    save();
    return players[count - 1].name;
  }
} // namespace standings
