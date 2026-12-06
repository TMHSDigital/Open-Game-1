#include "CSPlaytestRecorder.h"

#include "../CombatSimulator.h"
#include "Engine/Engine.h"
#include "Engine/GameEngine.h"
#include "FrameGrabber.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "ImagePixelData.h"
#include "ImageWriteQueue.h"
#include "ImageWriteTask.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Slate/SceneViewport.h"

namespace
{
	/** Carries a frame's number through the grabber, so a frame it skipped shows as a gap. */
	struct FCSFramePayload : IFramePayload
	{
		explicit FCSFramePayload(int64 InIndex) : Index(InIndex) {}
		int64 Index;
	};

	/** JPEG quality of the frames: high enough that limbs and the label stay sharp in a review. */
	constexpr int32 FrameQuality = 90;

	IImageWriteQueue& WriteQueue()
	{
		return FModuleManager::LoadModuleChecked<IImageWriteQueueModule>(TEXT("ImageWriteQueue")).GetWriteQueue();
	}
}

FCSPlaytestRecorder::~FCSPlaytestRecorder()
{
	if (bRecording)
	{
		Stop();
	}
}

bool FCSPlaytestRecorder::Start(const FString& InDir)
{
	if (bRecording)
	{
		return true;
	}
	const UGameEngine* GameEngine = Cast<UGameEngine>(GEngine);
	TSharedPtr<FSceneViewport> Viewport = GameEngine ? GameEngine->SceneViewport : nullptr;
	if (!GameEngine)
	{
		Problem = TEXT("not the game engine (only the game, -game, can record itself)");
	}
	else if (!Viewport.IsValid())
	{
		Problem = TEXT("the game has no scene viewport yet");
	}
	else if (Viewport->GetSize().X <= 0 || Viewport->GetSize().Y <= 0)
	{
		Problem = FString::Printf(TEXT("the game viewport is %dx%d"), Viewport->GetSize().X, Viewport->GetSize().Y);
	}
	else if (!Viewport->GetViewportWidget().IsValid())
	{
		Problem = TEXT("the game viewport has no widget to read back");
	}
	else
	{
		Problem.Reset();
	}
	if (!Problem.IsEmpty())
	{
		return false;
	}
	Dir = FPaths::ConvertRelativePathToFull(InDir);
	IFileManager::Get().MakeDirectory(*FPaths::Combine(Dir, TEXT("frames")), true);

	// The frame rate is the fixed time step's (the engine steps by it with -UseFixedTimeStep,
	// -Deterministic or -benchmark); without one, frames are as long as the machine takes, so the
	// video's timing is only approximate.
	if ((FApp::UseFixedTimeStep() || FApp::IsBenchmarking()) && FApp::GetFixedDeltaTime() > 0.0)
	{
		Fps = float(1.0 / FApp::GetFixedDeltaTime());
	}
	else
	{
		UE_LOG(LogCombatSimulator, Warning, TEXT("FCSPlaytestRecorder: no fixed time step (-Deterministic -fps=30); the recording's timing will drift"));
	}

	Requested = 0;
	NextToWrite = 0;
	Filled = 0;
	LastColors.Reset();
	Grabber = MakeShared<FFrameGrabber>(Viewport.ToSharedRef(), Viewport->GetSize());
	Grabber->StartCapturingFrames();
	bRecording = true;
	UE_LOG(LogCombatSimulator, Log, TEXT("FCSPlaytestRecorder: recording %dx%d at %.0f fps to %s"), Viewport->GetSize().X, Viewport->GetSize().Y, Fps, *Dir);
	return true;
}

void FCSPlaytestRecorder::Tick()
{
	if (!bRecording || !Grabber.IsValid())
	{
		return;
	}
	Grabber->CaptureThisFrame(MakeShared<FCSFramePayload, ESPMode::ThreadSafe>(Requested));
	++Requested;
	WriteReady();
}

void FCSPlaytestRecorder::WriteReady()
{
	TArray<FCapturedFrameData> Frames = Grabber->GetCapturedFrames();
	for (FCapturedFrameData& Frame : Frames)
	{
		const FCSFramePayload* Payload = static_cast<const FCSFramePayload*>(Frame.Payload.Get());
		const int64 Index = Payload ? Payload->Index : NextToWrite;
		if (Index < NextToWrite)
		{
			continue;
		}
		// A frame the grabber never delivered: the one before (or, at the very start, this one) stands
		// in, so the frames stay numbered from 0 and frame N stays at N / fps.
		while (NextToWrite < Index)
		{
			const bool bFirst = LastColors.IsEmpty();
			EnqueueFrame(NextToWrite++, bFirst ? Frame.ColorBuffer : LastColors, bFirst ? Frame.BufferSize : LastSize);
			++Filled;
		}
		LastColors = MoveTemp(Frame.ColorBuffer);
		LastSize = Frame.BufferSize;
		EnqueueFrame(NextToWrite++, LastColors, LastSize);
	}
}

void FCSPlaytestRecorder::EnqueueFrame(int64 Index, const TArray<FColor>& Colors, FIntPoint Size)
{
	if (Colors.Num() != int64(Size.X) * Size.Y)
	{
		return;
	}
	TArray64<FColor> Pixels(Colors);
	for (FColor& Pixel : Pixels)
	{
		Pixel.A = 255;
	}
	TUniquePtr<FImageWriteTask> Task = MakeUnique<FImageWriteTask>();
	Task->PixelData = MakeUnique<TImagePixelData<FColor>>(Size, MoveTemp(Pixels));
	Task->Filename = FPaths::Combine(Dir, TEXT("frames"), FString::Printf(TEXT("%06lld.jpg"), Index));
	Task->Format = EImageFormat::JPEG;
	Task->CompressionQuality = FrameQuality;
	Task->bOverwriteFile = true;
	// Blocks when the writers fall behind: the game waits, which a fixed time step does not notice.
	WriteQueue().Enqueue(MoveTemp(Task), true);
}

void FCSPlaytestRecorder::Stop()
{
	if (!bRecording)
	{
		return;
	}
	bRecording = false;
	if (Grabber.IsValid())
	{
		// The frames asked for and already drawn are read back once the render thread catches up;
		// the one asked for this frame is not drawn yet and is left out.
		FlushRenderingCommands();
		WriteReady();
		Grabber->StopCapturingFrames();
		Grabber->Shutdown();
		Grabber.Reset();
	}
	WriteQueue().CreateFence().Wait();
	UE_LOG(LogCombatSimulator, Log, TEXT("FCSPlaytestRecorder: %lld frames written (%lld filled in)"), NextToWrite, Filled);
}
