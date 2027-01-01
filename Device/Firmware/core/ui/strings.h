// Every fixed text of the interface, in both languages. English wording follows the spec.
#pragma once
#include <string>
#include <string_view>

#include "core/model/settings.h"

namespace ui {

enum class S : uint16_t {
  // Home and notes
  Record, HoldSwitch, HoldForHome, Recording, Moment, JustNow,
  Back, Play, Stop, Delete,
  Transcript, FormattedText, Original, Translation, TopicVisual, Insights, Category, SuggestedActions, Reflection,
  // Settings
  Settings, Text, Layout, Radio, Sound, Battery, Storage, Sleep, Connect, Privacy, DeleteAll,
  Font, Size, Margin, Capitals, Navigation, Orientation, Ring, Home, Volume, Keys, Theme, RecordingSounds,
  Style, TopicText, SleepAfter, SleepNow, Online, WifiSync, Reset, Demo,
  Medium, Large, Normal, Small, None, Top, Right, Left, Portrait, Landscape, Down, On, Off, List, Hero,
  Pluck, Click, Soft, Shuffle, Topography, Halftone, Constellation,
  Dither, Burst, Few, Title, Min1, Min2, Min5, Sec30,
  NotesCount, NoteCount, AudioAndText,
  // Battery and storage
  NoHistory, TimeNotSet, Estimating, Now, Of, Recordings, Generated, Screenshots, Other, Free,
  CardType, Card, VolumeSize, CardOk, CardUnread, CardSmaller, CardFull,
  // Progress and results (spec 3.5, status words)
  Connecting, Reconnecting, Transcribing, Summarizing, Syncing, Buffering,
  Connected, Deleted, AllDeleted, NoAudio, RecFailed, StorageFull, AudioMissing, CannotPlay,
  Deleting, DeleteFailed, NoNotes, NoKnownWifi, WifiRefused, WifiNoAnswer, WifiError, Offline,
  NoWifiSaved, NoApiKey, SetupNeeded, KeyInvalid, NoCredit, ApiBusy, NoSpeech, SyncFailed,
  Busy, RadioFailed, StationUnavailable, TranscriptionFailed, NotWritable, DemoFirst, DemoOn, DemoOff,
  // Explanations: safe, cause, next step
  NotesAreSafe, HelpNoKnownWifi, HelpWifiRefused, HelpWifiNoAnswer, HelpWifiError, HelpOffline,
  HelpNoWifiSaved, HelpNoApiKey, HelpKeyInvalid, HelpNoCredit, HelpApiBusy, HelpSyncFailed, HelpSetupNeeded, HelpFailed, HelpRadioWifi,
  // Connect
  OpenIdeas, OpenIdeasHelp, PairedTitle, PairedHelp, SharedNotice, JoiningWifi, AppLinked,
  AppNotLinked, JoinRefused, JoinNotFound, JoinNoAnswer, JoinError, InvalidInput, DiskModeHint,
  // Online question
  AskOnline, AskOnlineBody, AskWaitingOne, AskWaiting, AskAccount, AskChange, No, Yes,
  // Reset
  ResetTitle, ResetErases, ResetKeeps, EraseCard, EraseCardBody, KeepCard, EraseAll, ResetNoCard, ResetPartly, Erasing,
  // Start and power
  InsertCard, ForeignCard, ForeignCardBody, ChargeNow, BatteryLow, UpdatesOff, UnsupportedTitle, UnsupportedBody,
  DevelopmentBuild,
  // Reader
  TopicLine, KindLine, AudienceLine, KeyPoints, Draft, When, Attendees, Agenda, Questions, NextSteps, Tasks,
  Groceries, Places, Writing, Meeting, Idea, Question,
  Count
};

std::string_view tr(S s, model::Language l);
// Labels, values and headings as the setting Capitals wants them. Sentences and notices keep their normal spelling (tr).
// `cased` is for fixed words; `named` for names that others chose, whose spelling only changes to capitals.
std::string cased(std::string_view words, const model::Settings& s);
std::string named(std::string_view name, const model::Settings& s);
std::string label(S s, const model::Settings& settings);

}  // namespace ui
