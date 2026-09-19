#include "Modules/ModuleManager.h"
#include "ULipSyncBakedData.h"
#include "ULipSyncProfile.h"
#include "ULipSyncComponent.h"
#include "ULipSyncSequencer.h"
#include "ULipSyncEditorLibrary.h"
#include "AssetToolsModule.h"
#include "AssetTypeActions_Base.h"
#include "DesktopPlatformModule.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "GameFramework/Actor.h"
#include "IDetailCustomization.h"
#include "ISequencer.h"
#include "ISequencerModule.h"
#include "ISequencerSection.h"
#include "MovieScene.h"
#include "MovieSceneTrackEditor.h"
#include "PropertyCustomizationHelpers.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "SequencerSectionPainter.h"
#include "Sound/SoundWave.h"
#include "Animation/AnimSequence.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "ULipSyncEditor"

class FULipSyncAssetActions : public FAssetTypeActions_Base
{
public:
	UClass* AssetClass;

	explicit FULipSyncAssetActions(UClass* Class) : AssetClass(Class)
	{
	}

	virtual FText GetName() const override
	{
		return AssetClass == UULipSyncProfile::StaticClass()
			       ? LOCTEXT("Profile", "uLipSync Profile")
			       : LOCTEXT("Baked", "uLipSync Baked Data");
	}

	virtual FColor GetTypeColor() const override { return FColor(72, 180, 210); }
	virtual UClass* GetSupportedClass() const override { return AssetClass; }
	virtual uint32 GetCategories() override { return EAssetTypeCategories::Animation; }

	virtual bool HasActions(const TArray<UObject*>&) const override
	{
		return AssetClass == UULipSyncBakedData::StaticClass();
	}

	virtual void GetActions(const TArray<UObject*>& Objects, FMenuBuilder& Menu) override
	{
		TArray<TWeakObjectPtr<UULipSyncBakedData>> Selected;
		for (auto* Object : Objects) if (auto* Data = Cast<UULipSyncBakedData>(Object)) Selected.Add(Data);
		Menu.AddMenuEntry(LOCTEXT("BatchBake", "Bake selected uLipSync data"), FText(), FSlateIcon(), FUIAction(
			                  FExecuteAction::CreateLambda([Selected]()
			                  {
				                  const FScopedTransaction Transaction(
					                  LOCTEXT("BatchTransaction", "Batch bake uLipSync"));
				                  for (const auto& Data : Selected)
				                  {
					                  FString Error;
					                  if (Data.IsValid() && !UULipSyncEditorLibrary::BakeSound(Data.Get(), Error))
						                  UE_LOG(LogTemp, Warning, TEXT("uLipSync %s: %s"), *Data->GetName(), *Error);
				                  }
			                  })));
	}
};

class FULipSyncDetails : public IDetailCustomization
{
	TWeakObjectPtr<UULipSyncProfile> Profile;
	TWeakObjectPtr<UULipSyncBakedData> Data;
	TWeakObjectPtr<USoundWave> CalibrationSound;
	FString Status;
	int32 Index = 0;
	float Start = 0, Duration = .25f;

public:
	static TSharedRef<IDetailCustomization> Make() { return MakeShared<FULipSyncDetails>(); }

	virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override
	{
		TArray<TWeakObjectPtr<UObject>> Objects;
		Builder.GetObjectsBeingCustomized(Objects);
		if (Objects.Num() != 1) return;
		Profile = Cast<UULipSyncProfile>(Objects[0].Get());
		Data = Cast<UULipSyncBakedData>(Objects[0].Get());
		auto& Category = Builder.EditCategory(TEXT("uLipSync Tools"), LOCTEXT("Tools", "uLipSync Tools"),
		                                      ECategoryPriority::Important);
		if (Data.IsValid())
		{
			Category.AddCustomRow(LOCTEXT("Bake", "Bake Sound")).WholeRowContent()[SNew(SButton)
			.Text(LOCTEXT("Bake", "Bake Sound"))
			.OnClicked_Lambda([this]()
			{
				const FScopedTransaction Transaction(LOCTEXT("BakeTransaction", "Bake uLipSync"));
				if (UULipSyncEditorLibrary::BakeSound(Data.Get(), Status)) Status = TEXT(
					"Bake complete. Save the asset.");
				return FReply::Handled();
			})];
			Category.AddCustomRow(LOCTEXT("ExportAnimation", "Export Animation")).WholeRowContent()[SNew(SButton)
			.Text(LOCTEXT("ExportAnimation", "Export Animation"))
			.OnClicked_Lambda([this]()
			{
				if (Data.IsValid())
				{
					auto* Animation = UULipSyncEditorLibrary::ExportAnimation(
						Data.Get(), Data->ExportSkeleton, Data->ExportMappings, Data->ExportPackagePath,
						Data->ExportSmoothness, Data->bExportBlendPhonemes, Status);
					if (Animation) Status = TEXT("Created ") + Animation->GetPathName() + TEXT(
						". Save the animation and skeleton.");
				}
				return FReply::Handled();
			})];
		}
		if (Profile.IsValid())
		{
			Category.AddCustomRow(LOCTEXT("JSON", "JSON")).WholeRowContent()
			[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Import", "Import Unity JSON")).OnClicked_Lambda([this]()
				{
					ChooseJson(false);
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Export", "Export Unity JSON")).OnClicked_Lambda([this]()
				{
					ChooseJson(true);
					return FReply::Handled();
				})
			]];
			Category.AddCustomRow(LOCTEXT("Sound", "Calibration Sound")).NameContent()[SNew(STextBlock).Text(
					LOCTEXT("Sound", "Calibration Sound"))]
				.ValueContent()[SNew(SObjectPropertyEntryBox)
				.AllowedClass(USoundWave::StaticClass())
				.ObjectPath_Lambda([this]()
				{
					return CalibrationSound.IsValid() ? CalibrationSound->GetPathName() : FString();
				})
				.OnObjectChanged_Lambda([this](const FAssetData& Asset)
				{
					CalibrationSound = Cast<USoundWave>(Asset.GetAsset());
				})];
			Category.AddCustomRow(LOCTEXT("Index", "Phoneme Index")).NameContent()[SNew(STextBlock).Text(
					LOCTEXT("Index", "Phoneme Index"))]
				.ValueContent()[SNew(SNumericEntryBox<int32>)
				.Value_Lambda([this]() { return Index; })
				.MinValue(0)
				.OnValueChanged_Lambda([this](int32 V) { Index = V; })];
			Category.AddCustomRow(LOCTEXT("Start", "Start Seconds")).NameContent()[SNew(STextBlock).Text(
					LOCTEXT("Start", "Start Seconds"))]
				.ValueContent()[SNew(SNumericEntryBox<float>)
				.Value_Lambda([this]() { return Start; })
				.MinValue(0)
				.OnValueChanged_Lambda([this](float V) { Start = V; })];
			Category.AddCustomRow(LOCTEXT("Duration", "Duration Seconds")).NameContent()[SNew(STextBlock).Text(
					LOCTEXT("Duration", "Duration Seconds"))]
				.ValueContent()[SNew(SNumericEntryBox<float>)
				.Value_Lambda([this]() { return Duration; })
				.MinValue(.001f)
				.OnValueChanged_Lambda([this](float V) { Duration = V; })];
			Category.AddCustomRow(LOCTEXT("Calibrate", "Calibrate from Sound")).WholeRowContent()[SNew(SButton)
			.Text(LOCTEXT("Calibrate", "Calibrate from Sound"))
			.OnClicked_Lambda([this]()
			{
				const FScopedTransaction Transaction(LOCTEXT("CalibrationTransaction", "Calibrate uLipSync"));
				if (UULipSyncEditorLibrary::CalibrateFromSound(Profile.Get(), Index, CalibrationSound.Get(), Start,
				                                               Duration, Status)) Status = TEXT(
					"Calibration complete. Save the profile.");
				return FReply::Handled();
			})];
		}
		Category.AddCustomRow(LOCTEXT("Status", "Status")).WholeRowContent()[
			SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]() { return FText::FromString(Status); })];
	}

	void ChooseJson(bool bExport)
	{
		auto* Desktop = FDesktopPlatformModule::Get();
		if (!Desktop || !Profile.IsValid()) return;
		TArray<FString> Files;
		const void* Parent = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr);
		const bool bSelected = bExport
			                       ? Desktop->SaveFileDialog(Parent, TEXT("Export uLipSync Profile"), TEXT(""),
			                                                 TEXT("Profile.json"), TEXT("uLipSync JSON|*.json"), 0,
			                                                 Files)
			                       : Desktop->OpenFileDialog(Parent, TEXT("Import uLipSync Profile"), TEXT(""),
			                                                 TEXT(""), TEXT("uLipSync JSON|*.json"), 0, Files);
		if (!bSelected || Files.IsEmpty()) return;
		if (bExport) Status = Profile->ExportJsonFile(Files[0])
			                      ? TEXT("Export complete.")
			                      : TEXT("Could not write file.");
		else
		{
			const FScopedTransaction Transaction(LOCTEXT("ImportTransaction", "Import uLipSync profile"));
			if (Profile->ImportJsonFile(Files[0], Status))
			{
				Profile->MarkPackageDirty();
				Status = TEXT("Import complete. Reopen details to refresh expanded arrays.");
			}
		}
	}
};

class FULipSyncSectionUI : public ISequencerSection
{
	UULipSyncSection& Section;

public:
	explicit FULipSyncSectionUI(UULipSyncSection& InSection) : Section(InSection)
	{
	}

	virtual UMovieSceneSection* GetSectionObject() override { return &Section; }

	virtual FText GetSectionTitle() const override
	{
		return Section.BakedData
			       ? FText::FromName(Section.BakedData->GetFName())
			       : LOCTEXT("AssignBaked", "Assign Baked Data in Properties");
	}

	virtual int32 OnPaintSection(FSequencerSectionPainter& Painter) const override
	{
		return Painter.PaintSectionBackground(FLinearColor(.08f, .5f, .65f));
	}
};

class FULipSyncTrackEditor : public FMovieSceneTrackEditor
{
public:
	explicit FULipSyncTrackEditor(TSharedRef<ISequencer> Sequencer) : FMovieSceneTrackEditor(Sequencer)
	{
	}

	static TSharedRef<ISequencerTrackEditor> Create(TSharedRef<ISequencer> Sequencer)
	{
		return MakeShared<FULipSyncTrackEditor>(Sequencer);
	}

	virtual bool SupportsType(TSubclassOf<UMovieSceneTrack> Class) const override
	{
		return Class == UULipSyncTrack::StaticClass();
	}

	virtual TSharedRef<ISequencerSection>
	MakeSectionInterface(UMovieSceneSection& Section, UMovieSceneTrack&, FGuid) override
	{
		return MakeShared<FULipSyncSectionUI>(*CastChecked<UULipSyncSection>(&Section));
	}

	virtual void BuildObjectBindingTrackMenu(FMenuBuilder& Menu, const TArray<FGuid>& Bindings,
	                                         const UClass* ObjectClass) override
	{
		if (!ObjectClass || (!ObjectClass->IsChildOf(AActor::StaticClass()) && !ObjectClass->IsChildOf(
			UULipSyncComponent::StaticClass()))) return;
		Menu.AddMenuEntry(
			LOCTEXT("AddTrack", "uLipSync"),
			LOCTEXT("AddTrackTooltip", "Add a lip-sync track. Actor must have a uLipSync component."), FSlateIcon(),
			FUIAction(FExecuteAction::CreateSP(this, &FULipSyncTrackEditor::AddTracks, Bindings)));
	}

	void AddTracks(TArray<FGuid> Bindings)
	{
		const FScopedTransaction Transaction(LOCTEXT("TrackTransaction", "Add uLipSync track"));
		UMovieScene* Scene = GetFocusedMovieScene();
		if (!Scene) return;
		Scene->Modify();
		for (const auto& Binding : Bindings) AddSection(Scene->AddTrack<UULipSyncTrack>(Binding), nullptr);
		GetSequencer()->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	}

	void AddSection(UULipSyncTrack* Track, UULipSyncBakedData* Data)
	{
		if (!Track) return;
		Track->Modify();
		auto* Section = CastChecked<UULipSyncSection>(Track->CreateNewSection());
		Section->BakedData = Data;
		const FFrameNumber Start = GetSequencer()->GetLocalTime().Time.FrameNumber;
		const float Duration = Data ? Data->Duration : 1.f;
		const int32 Length =
			FMath::Max(1, (Duration * GetFocusedMovieScene()->GetTickResolution()).CeilToFrame().Value);
		Section->SetRange(TRange<FFrameNumber>(Start, Start + Length));
		Track->AddSection(*Section);
	}

	virtual void BuildTrackContextMenu(FMenuBuilder& Menu, UMovieSceneTrack* Track) override
	{
		TWeakObjectPtr<UULipSyncTrack> WeakTrack = Cast<UULipSyncTrack>(Track);
		Menu.AddMenuEntry(LOCTEXT("AddSection", "Add uLipSync Section"), FText(), FSlateIcon(), FUIAction(
			                  FExecuteAction::CreateLambda([this, WeakTrack]()
			                  {
				                  const FScopedTransaction Transaction(
					                  LOCTEXT("SectionTransaction", "Add uLipSync section"));
				                  AddSection(WeakTrack.Get(), nullptr);
				                  GetSequencer()->NotifyMovieSceneDataChanged(
					                  EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
			                  })));
	}

	virtual bool HandleAssetAdded(UObject* Asset, const FGuid& Binding) override
	{
		auto* Data = Cast<UULipSyncBakedData>(Asset);
		if (!Data || !Binding.IsValid() || !GetFocusedMovieScene()) return false;
		const FScopedTransaction Transaction(LOCTEXT("DropTransaction", "Add uLipSync baked data"));
		auto* Scene = GetFocusedMovieScene();
		Scene->Modify();
		auto* Track = Scene->FindTrack<UULipSyncTrack>(Binding);
		if (!Track) Track = Scene->AddTrack<UULipSyncTrack>(Binding);
		AddSection(Track, Data);
		GetSequencer()->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
		return true;
	}
};

class FULipSyncEditorModule : public IModuleInterface
{
	FDelegateHandle TrackHandle;
	TArray<TSharedPtr<IAssetTypeActions>> Actions;

public:
	virtual void StartupModule() override
	{
		if (IsRunningCommandlet()) return;
		auto& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		for (UClass* Class : {UULipSyncProfile::StaticClass(), UULipSyncBakedData::StaticClass()})
		{
			auto Action = MakeShared<FULipSyncAssetActions>(Class);
			AssetTools.RegisterAssetTypeActions(Action);
			Actions.Add(Action);
		}
		auto& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
		Properties.RegisterCustomClassLayout(
			TEXT("ULipSyncProfile"), FOnGetDetailCustomizationInstance::CreateStatic(&FULipSyncDetails::Make));
		Properties.RegisterCustomClassLayout(
			TEXT("ULipSyncBakedData"), FOnGetDetailCustomizationInstance::CreateStatic(&FULipSyncDetails::Make));
		TrackHandle = FModuleManager::LoadModuleChecked<ISequencerModule>(TEXT("Sequencer")).RegisterTrackEditor(
			FOnCreateTrackEditor::CreateStatic(&FULipSyncTrackEditor::Create));
	}

	virtual void ShutdownModule() override
	{
		if (IsRunningCommandlet()) return;
		if (auto* Sequencer = FModuleManager::GetModulePtr<ISequencerModule>(TEXT("Sequencer"))) Sequencer->
			UnRegisterTrackEditor(TrackHandle);
		if (auto* Properties = FModuleManager::GetModulePtr<FPropertyEditorModule>(TEXT("PropertyEditor")))
		{
			Properties->UnregisterCustomClassLayout(TEXT("ULipSyncProfile"));
			Properties->UnregisterCustomClassLayout(TEXT("ULipSyncBakedData"));
		}
		if (auto* Assets = FModuleManager::GetModulePtr<FAssetToolsModule>(TEXT("AssetTools"))) for (
			const auto& Action : Actions) Assets->Get().UnregisterAssetTypeActions(Action.ToSharedRef());
		Actions.Reset();
	}
};

IMPLEMENT_MODULE(FULipSyncEditorModule, ULipSyncEditor)
#undef LOCTEXT_NAMESPACE
