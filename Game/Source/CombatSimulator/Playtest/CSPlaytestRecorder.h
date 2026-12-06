#pragma once

#include "CoreMinimal.h"

class FFrameGrabber;

/**
 * Records a play-test from inside the game, so nothing is taken from the screen: the window can be
 * covered, moved or rendered off screen (-RenderOffScreen) while the owner uses the machine.
 *
 * Every frame the game draws is read back from its own back buffer (FFrameGrabber, which takes the
 * whole window: the world, the HUD's label and the pause screen) and written as Dir/frames/NNNNNN.jpg
 * on the image write queue's worker threads.
 *
 * The recording is in game time, not wall-clock time: run with a fixed time step (-Deterministic
 * -fps=30), every frame is 1/30 s of the game however long the machine takes to draw it, and frame
 * N of the video is the Nth frame asked for. It has no sound: the engine's non-realtime audio
 * renderer, the only sound that keeps the game's clock, came out about a quarter of its length
 * when tried (issue #146), so the play-test runs with -nosound and plays nothing aloud.
 *
 * tools/ue/playtest.ps1 starts the game with -CSPlaytestRecord=<dir> and turns the frames into the
 * recording.
 */
class COMBATSIMULATOR_API FCSPlaytestRecorder
{
public:
	~FCSPlaytestRecorder();

	/** Starts recording into Dir (made if missing). False when there is no game window to read back yet (GetProblem says why). */
	bool Start(const FString& InDir);

	/** Asks for the frame being made now and writes the frames that are ready. Once a frame, on the game thread. */
	void Tick();

	/** Writes what is left of the frames and waits until they are on disk. */
	void Stop();

	bool IsRecording() const { return bRecording; }

	/** Why the last Start failed; empty when it did not. Also written to the play-test's events, since a Shipping game keeps no log. */
	const FString& GetProblem() const { return Problem; }

	/** Seconds into the recording of the frame being made now (the frames asked for so far over the frame rate). */
	double GetSeconds() const { return Fps > 0.f ? double(Requested) / Fps : 0.0; }

	float GetFps() const { return Fps; }
	int64 GetFramesWritten() const { return NextToWrite; }
	/** Frames the grabber never delivered, written as copies of the frame before so the video keeps its timing. */
	int64 GetFramesFilled() const { return Filled; }

private:
	void WriteReady();
	void EnqueueFrame(int64 Index, const TArray<FColor>& Colors, FIntPoint Size);

	TSharedPtr<FFrameGrabber> Grabber;
	FString Dir;
	FString Problem;
	float Fps = 30.f;
	int64 Requested = 0;
	int64 NextToWrite = 0;
	int64 Filled = 0;
	bool bRecording = false;
	/** The last frame written, for filling a frame the grabber skipped. */
	TArray<FColor> LastColors;
	FIntPoint LastSize = FIntPoint::ZeroValue;
};
