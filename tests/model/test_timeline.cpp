#include "model/Timeline.hpp"

#include "model/Document.hpp"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <vector>

using namespace gv::model;

namespace {

constexpr int kRate = 10; // frames per second: whole-second times land on whole frames

/// Decoded audio for the mixing tests: each file is a ramp or a constant, so every frame says where it came from.
struct FakeFiles
{
    std::map<std::filesystem::path, std::vector<float>> files;

    /// `frames` stereo frames: left = first + n, right = -(first + n).
    void Ramp(const std::filesystem::path& path, int frames, float first)
    {
        auto& pcm = files[path];
        for (int n = 0; n < frames; ++n)
        {
            pcm.push_back(first + static_cast<float>(n));
            pcm.push_back(-(first + static_cast<float>(n)));
        }
    }

    auto Lookup() const -> ClipAudio
    {
        return [this](const std::filesystem::path& path) -> std::span<const float> {
            const auto it = files.find(path);
            return it == files.end() ? std::span<const float>{} : std::span<const float>(it->second);
        };
    }
};

/// The left channel of `frames` frames mixed from `first`.
auto Left(const Timeline& timeline, const FakeFiles& files, int64_t first, int frames, const std::string& track = {}) -> std::vector<float>
{
    std::vector<float> stereo(static_cast<size_t>(frames) * 2, 99.f); // Mix replaces what's there
    Mix(timeline, kRate, first, stereo, files.Lookup(), track);
    std::vector<float> left;
    for (size_t i = 0; i < stereo.size(); i += 2)
        left.push_back(stereo[i]);
    return left;
}

} // namespace

TEST_CASE("timeline edits: tracks, clips and cues")
{
    Timeline timeline;
    CHECK(timeline.Empty());
    CHECK(AddTrack(timeline, "Drums") == 0);
    CHECK(AddTrack(timeline) == 1);
    CHECK(timeline.tracks[0].id == "track-1");
    CHECK(timeline.tracks[1].id == "track-2");
    CHECK(timeline.tracks[0].name == "Drums");

    SECTION("clips stay sorted by start, and moving can change track")
    {
        CHECK(AddClip(timeline, 0, "/b.wav", 5.0) == 0);
        CHECK(AddClip(timeline, 0, "/a.wav", 1.0) == 0);
        CHECK(AddClip(timeline, 0, "/c.wav", -3.0) == 0); // clamped to the start
        CHECK(timeline.tracks[0].clips[0].start == 0.0);
        CHECK(AddClip(timeline, 7, "/x.wav", 0.0) == -1);

        CHECK(MoveClip(timeline, 0, 0, 9.0) == 2); // /c.wav now last
        CHECK(timeline.tracks[0].clips[2].path == "/c.wav");
        CHECK(MoveClip(timeline, 0, 2, 2.0, 1) == 0);
        CHECK(timeline.tracks[0].clips.size() == 2);
        CHECK(timeline.tracks[1].clips[0].path == "/c.wav");
        CHECK(timeline.tracks[1].clips[0].start == 2.0);
        CHECK(MoveClip(timeline, 0, 5, 1.0) == -1);
        CHECK(MoveClip(timeline, 0, 0, 1.0, 9) == -1);

        CHECK(TrimClip(timeline, 0, 1, 0.5, -1.0));
        CHECK(timeline.tracks[0].clips[1].trimIn == 0.5);
        CHECK(timeline.tracks[0].clips[1].trimOut == 0.0);
        CHECK_FALSE(TrimClip(timeline, 0, 9, 0.0, 0.0));

        CHECK(DeleteClip(timeline, 0, 0));
        CHECK(timeline.tracks[0].clips.front().path == "/b.wav");
        CHECK_FALSE(DeleteClip(timeline, 0, 4));
    }

    SECTION("a deleted track's id is free again; live ids are never reused")
    {
        CHECK(DeleteTrack(timeline, 0));
        CHECK_FALSE(DeleteTrack(timeline, 3));
        CHECK(AddTrack(timeline) == 1);
        CHECK(timeline.tracks[1].id == "track-1"); // free again
        CHECK(AddTrack(timeline) == 2);
        CHECK(timeline.tracks[2].id == "track-3");
    }

    SECTION("cues stay sorted by time and pick the scene showing")
    {
        CHECK(AddCue(timeline, 84.0, "scene-3") == 0);
        CHECK(AddCue(timeline, 10.0, "scene-1") == 0);
        CHECK(AddCue(timeline, 30.0, "scene-2") == 1);
        CHECK(CuedScene(timeline, 5.0).empty());
        CHECK(CuedScene(timeline, 10.0) == "scene-1");
        CHECK(CuedScene(timeline, 50.0) == "scene-2");
        CHECK(CuedScene(timeline, 1000.0) == "scene-3");

        CHECK(MoveCue(timeline, 0, 40.0) == 1); // scene-1 now after scene-2
        CHECK(CuedScene(timeline, 35.0) == "scene-2");
        CHECK(CuedScene(timeline, 45.0) == "scene-1");
        CHECK(MoveCue(timeline, 9, 1.0) == -1);
        CHECK(DeleteCue(timeline, 0));
        CHECK(timeline.cues.size() == 2);
        CHECK_FALSE(DeleteCue(timeline, 2));
    }
}

TEST_CASE("timeline edits are undoable through the document")
{
    Document document(Performance{}, "/show.json");
    Performance edited = document.Get();
    AddClip(edited.timeline, AddTrack(edited.timeline), "/song.wav", 3.0);
    document.Edit(edited, "Add clip");
    CHECK(document.Get().timeline.tracks[0].clips.size() == 1);
    document.Undo();
    CHECK(document.Get().timeline.Empty());
    document.Redo();
    CHECK(document.Get().timeline.tracks[0].clips[0].start == 3.0);
}

TEST_CASE("cues: picking, re-pointing and removing a scene's cues")
{
    Timeline timeline;
    AddCue(timeline, 10.0, "a");
    AddCue(timeline, 20.0, "b");
    AddCue(timeline, 20.0, "c"); // same time: added later, so it wins
    AddCue(timeline, 30.0, "a");

    CHECK(CuedScene(timeline, 9.9).empty()); // before the first cue
    CHECK(CuedScene(timeline, 20.0) == "c");
    CHECK(CrossedCueScene(timeline, 10.0, 19.9).empty()); // a cue exactly at `from` was already passed
    CHECK(CrossedCueScene(timeline, 9.9, 10.0) == "a");
    CHECK(CrossedCueScene(timeline, 15.0, 25.0) == "c");

    CHECK(SetCueScene(timeline, 0, "b"));
    CHECK(CuedScene(timeline, 10.0) == "b");
    CHECK_FALSE(SetCueScene(timeline, 4, "b"));

    CHECK(DeleteCuesOf(timeline, "b") == 2);
    REQUIRE(timeline.cues.size() == 2);
    CHECK(timeline.cues[0].sceneId == "c");
    CHECK(timeline.cues[1].sceneId == "a");
}

TEST_CASE("following cues: each crossing switches once, seeks show the cued scene, paused does nothing")
{
    Timeline timeline;
    AddCue(timeline, 0.0, "intro");
    AddCue(timeline, 2.0, "drop");
    AddCue(timeline, 4.0, "outro");
    CueFollower follower;
    const auto frame = [&](bool playing, double seconds) { return FollowCues(timeline, follower, playing, seconds); };

    SECTION("playing through")
    {
        CHECK(frame(true, 0.0) == "intro"); // starting to play shows the scene cued at the playhead
        CHECK(frame(true, 0.5).empty());
        CHECK(frame(true, 1.4).empty());
        CHECK(frame(true, 1.99).empty());
        CHECK(frame(true, 2.0) == "drop"); // reaching a cue crosses it
        CHECK(frame(true, 2.0).empty());   // the same frame time again: not twice
        CHECK(frame(true, 2.5).empty());
        CHECK(frame(true, 4.2) == "outro");
        CHECK(frame(true, 5.0).empty());
    }
    SECTION("paused, nothing switches, even when seeking")
    {
        CHECK(frame(false, 0.0).empty());
        CHECK(frame(false, 3.0).empty());
        CHECK(frame(false, 4.5).empty());
        CHECK(frame(true, 4.5) == "outro"); // playing again picks up where the playhead is
    }
    SECTION("seeking while playing shows the last cue's scene")
    {
        frame(true, 3.0);
        CHECK(frame(true, 0.5) == "intro"); // back
        CHECK(frame(true, 3.5) == "drop");  // more than kCueJumpSeconds ahead: a jump, not a crossing
        CHECK(frame(true, 3.6).empty());
    }
    SECTION("before the first cue, nothing is cued")
    {
        timeline.cues.erase(timeline.cues.begin());
        CHECK(frame(true, 1.0).empty());
        CHECK(frame(true, 2.5) == "drop");
    }
}

TEST_CASE("deleting a scene removes its cues, in one undoable edit")
{
    Performance performance;
    performance.scenes.resize(2);
    performance.scenes[0].id = "keep";
    performance.scenes[1].id = "gone";
    AddCue(performance.timeline, 1.0, "gone");
    AddCue(performance.timeline, 2.0, "keep");
    AddCue(performance.timeline, 3.0, "gone");
    Document document(performance, "");

    Performance edited = document.Get();
    REQUIRE(DeleteScene(edited, 1));
    document.Edit(edited, "Delete Scene");
    REQUIRE(document.Get().timeline.cues.size() == 1);
    CHECK(document.Get().timeline.cues[0].sceneId == "keep");

    document.Undo();
    CHECK(document.Get().scenes.size() == 2);
    CHECK(document.Get().timeline.cues.size() == 3);
}

TEST_CASE("mixing: placement, silence between clips, trims and gains")
{
    FakeFiles files;
    files.Ramp("/a.wav", 10, 1.f); // 1 second: 1..10
    Timeline timeline;
    AddTrack(timeline);
    AddClip(timeline, 0, "/a.wav", 1.0);   // frames 10..19
    AddClip(timeline, 0, "/a.wav", 2.5);   // frames 25..34
    TrimClip(timeline, 0, 1, 0.2, 0.3);    // plays file frames 2..6 (values 3..7) at 25..29
    timeline.tracks[0].clips[1].gain = 2.f;

    const auto left = Left(timeline, files, 8, 24); // frames 8..31
    const std::vector<float> expected = {0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 0, 0, 0, 0, 6, 8, 10, 12, 14, 0, 0};
    CHECK(left == expected);

    std::vector<float> stereo(4);
    Mix(timeline, kRate, 10, stereo, files.Lookup());
    CHECK(stereo == std::vector<float>{1, -1, 2, -2}); // both channels

    SECTION("track volume scales every clip")
    {
        timeline.tracks[0].volume = 0.5f;
        CHECK(Left(timeline, files, 10, 2) == std::vector<float>{0.5f, 1.f});
    }
    SECTION("a file that isn't decoded is silent")
    {
        files.files.clear();
        CHECK(Left(timeline, files, 0, 40) == std::vector<float>(40, 0.f));
    }
    SECTION("trimmed past its length, a clip is silent")
    {
        TrimClip(timeline, 0, 0, 0.6, 0.6);
        CHECK(Left(timeline, files, 10, 10) == std::vector<float>(10, 0.f));
    }
}

TEST_CASE("mixing: overlapping clips sum, mute and solo, one track alone")
{
    FakeFiles files;
    files.Ramp("/drums.wav", 4, 1.f);   // 1..4
    files.Ramp("/bass.wav", 4, 100.f);  // 100..103
    Timeline timeline;
    AddTrack(timeline, "Drums");
    AddTrack(timeline, "Bass");
    AddClip(timeline, 0, "/drums.wav", 0.0);
    AddClip(timeline, 0, "/drums.wav", 0.2); // overlaps itself on the same track
    AddClip(timeline, 1, "/bass.wav", 0.0);

    CHECK(Left(timeline, files, 0, 6) == std::vector<float>{101, 103, 106, 109, 3, 4});

    timeline.tracks[1].mute = true;
    CHECK(Left(timeline, files, 0, 3) == std::vector<float>{1, 2, 4});
    CHECK(Left(timeline, files, 0, 3, "track-2") == std::vector<float>{0, 0, 0}); // muted is silent alone too
    CHECK(Left(timeline, files, 0, 3, "track-1") == std::vector<float>{1, 2, 4});
    CHECK(Left(timeline, files, 0, 2, "no-such-track") == std::vector<float>{0, 0});

    timeline.tracks[1].mute = false;
    timeline.tracks[1].solo = true;
    CHECK(Left(timeline, files, 0, 3) == std::vector<float>{100, 101, 102});
    CHECK(Left(timeline, files, 0, 1, "track-1") == std::vector<float>{0}); // not soloed: silent alone too
    CHECK(Left(timeline, files, 0, 1, "track-2") == std::vector<float>{100});
    timeline.tracks[0].solo = true;
    CHECK(Left(timeline, files, 0, 1) == std::vector<float>{101});
    timeline.tracks[0].mute = true; // mute wins over solo
    CHECK(Left(timeline, files, 0, 1) == std::vector<float>{100});
}

TEST_CASE("mixing: a track out of the mix is heard only by what follows it alone")
{
    FakeFiles files;
    files.Ramp("/song.wav", 2, 1.f);  // 1, 2
    files.Ramp("/kick.wav", 2, 100.f); // 100, 101
    Timeline timeline;
    AddTrack(timeline, "Song");
    AddTrack(timeline, "Kick stem");
    AddClip(timeline, 0, "/song.wav", 0.0);
    AddClip(timeline, 1, "/kick.wav", 0.0);
    timeline.tracks[1].inMix = false;

    CHECK(Left(timeline, files, 0, 2) == std::vector<float>{1, 2});                 // as heard, and "All tracks"
    CHECK(Left(timeline, files, 0, 2, "track-2") == std::vector<float>{100, 101}); // an Audio In following it
    CHECK(Left(timeline, files, 0, 2, "track-1") == std::vector<float>{1, 2});

    SECTION("mute still beats everything")
    {
        timeline.tracks[1].mute = true;
        CHECK(Left(timeline, files, 0, 2, "track-2") == std::vector<float>{0, 0});
    }
    SECTION("solo is about what you hear, so it leaves the stem alone")
    {
        timeline.tracks[0].solo = true;
        CHECK(Left(timeline, files, 0, 1, "track-2") == std::vector<float>{100});
        timeline.tracks[0].solo = false;
        timeline.tracks[1].solo = true; // a soloed stem doesn't silence the mix
        CHECK(Left(timeline, files, 0, 1) == std::vector<float>{1});
        CHECK(Left(timeline, files, 0, 1, "track-1") == std::vector<float>{1});
    }
}

TEST_CASE("mixing: clip placement is exact at real sample rates")
{
    FakeFiles files;
    files.Ramp("/a.wav", 48000, 1.f);
    Timeline timeline;
    AddTrack(timeline);
    AddClip(timeline, 0, "/a.wav", 1.0 / 3.0); // frame 16000 at 48 kHz
    std::vector<float> stereo(4);
    Mix(timeline, 48000, 16000 - 1, stereo, files.Lookup());
    CHECK(stereo[0] == 0.f);
    CHECK(stereo[2] == 1.f);
    Mix(timeline, 48000, 16000 + 47999, stereo, files.Lookup());
    CHECK(stereo[0] == 48000.f);
    CHECK(stereo[2] == 0.f); // past the end
}
