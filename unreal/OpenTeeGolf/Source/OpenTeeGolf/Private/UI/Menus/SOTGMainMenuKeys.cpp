// The main menu's Key bindings page (see SOTGMainMenu.h): the round's keys, as the player has them
// (OTGKeys.h). Each action has two; a click on one, then a key press, puts that key there.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGAddOns.h"
#include "App/OTGKeys.h"
#include "Framework/Application/SlateApplication.h"

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	const FLinearColor KeyWarn(1.f, 0.72f, 0.35f, 1.f);

	// Waiting for a key: takes the keyboard (keeps it while it waits) and hands on the next key
	// pressed - Esc gives up
	class SOTGKeyCatcher : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGKeyCatcher) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TFunction<void(const FKey&)> InOnKey, TFunction<void()> InOnCancel, bool bInPad = false)
		{
			bPad = bInPad;
			OnKey = MoveTemp(InOnKey);
			OnCancel = MoveTemp(InOnCancel);
			ChildSlot
			[
				SNew(SBox).MinDesiredWidth(150)
				[
					SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0.20f, 0.52f, 0.26f, 0.95f)).Padding(FMargin(12, 6)).HAlign(HAlign_Center)
					[Text(bPad ? TEXT("Press a gamepad button   (Esc: cancel)") : TEXT("Press a key   (Esc: cancel)"), 13, Ink, "Bold")]
				]
			];
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual void Tick(const FGeometry& G, const double Time, const float Dt) override
		{
			SCompoundWidget::Tick(G, Time, Dt);
			if (!bDone && !HasKeyboardFocus() && FSlateApplication::IsInitialized())
				FSlateApplication::Get().SetKeyboardFocus(SharedThis(this), EFocusCause::SetDirectly);
		}
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& Ev) override
		{
			const FKey K = Ev.GetKey();
			if (bDone || (bPad && K != EKeys::Escape && !otg::keys::IsPadButton(K))) return FReply::Handled();
			bDone = true;
			if (K == EKeys::Escape) { if (OnCancel) OnCancel(); }
			else if (OnKey) OnKey(K);
			return FReply::Handled();
		}

	private:
		TFunction<void(const FKey&)> OnKey;
		TFunction<void()> OnCancel;
		bool bDone = false, bPad = false;
	};
}

TSharedRef<SWidget> SOTGMainMenu::KeysPage()
{
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	const bool bPads = otg::addons::On(TEXT("gamepad"));   // (a gamepad button each)
	for (const otg::keys::FAction& A : otg::keys::Actions())
	{
		if (!A.On()) continue;   // (its add-on is off)
		const FString Id = A.Id;
		const TArray<FKey> Keys = otg::keys::Get(Id);
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(300)[Text(A.Label, 15, Ink, "Bold")]];
		for (int32 i = 0; i < otg::keys::MaxKeys; i++)
		{
			const bool bHas = Keys.IsValidIndex(i);
			TSharedRef<SWidget> W = SNullWidget::NullWidget;
			if (KeyAction == Id && KeySlot == i)
			{
				W = SNew(SOTGKeyCatcher,
					[this, Id, i](const FKey& K) {
						TArray<FKey> Now = otg::keys::Get(Id);
						if (Now.IsValidIndex(i)) Now[i] = K; else Now.Add(K);
						TArray<FKey> Unique;
						for (const FKey& X : Now) Unique.AddUnique(X);
						otg::keys::Set(Id, Unique);
						KeyAction.Reset();
						Rebuild();
					},
					[this]() { KeyAction.Reset(); Rebuild(); });
			}
			else
			{
				// (the second only once there's a first)
				if (!bHas && i > Keys.Num()) { H->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(150)]; continue; }
				TSharedRef<SHorizontalBox> K = SNew(SHorizontalBox);
				K->AddSlot().AutoWidth()
				[
					SNew(SBox).MinDesiredWidth(150)
					[
						Button(bHas ? otg::keys::KeyName(Keys[i]) : FString(TEXT("+ add a key")), [this, Id, i]() { KeyAction = Id; KeySlot = i; Rebuild(); }, 14)
					]
				];
				if (bHas)
					K->AddSlot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).ToolTipText(FText::FromString(TEXT("Take this key off")))
						[Ghost(TEXT("x"), [this, Id, i]() { TArray<FKey> Now = otg::keys::Get(Id); if (Now.IsValidIndex(i)) Now.RemoveAt(i); otg::keys::Set(Id, Now); KeyAction.Reset(); Rebuild(); }, 12)]
					];
				W = K;
			}
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[W];
		}
		// (its gamepad button)
		const FKey Pad = otg::keys::Pad(Id);
		if (bPads)
		{
			TSharedRef<SWidget> W = SNullWidget::NullWidget;
			if (KeyAction == Id && KeySlot == otg::keys::MaxKeys)
				W = SNew(SOTGKeyCatcher, [this, Id](const FKey& K) { otg::keys::SetPad(Id, K); KeyAction.Reset(); Rebuild(); }, [this]() { KeyAction.Reset(); Rebuild(); }, true);
			else
			{
				TSharedRef<SHorizontalBox> K = SNew(SHorizontalBox);
				K->AddSlot().AutoWidth()[SNew(SBox).MinDesiredWidth(150)[Button(Pad.IsValid() ? otg::keys::KeyName(Pad) : FString(TEXT("+ add a button")), [this, Id]() { KeyAction = Id; KeySlot = otg::keys::MaxKeys; Rebuild(); }, 14)]];
				if (Pad.IsValid())
					K->AddSlot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).ToolTipText(FText::FromString(TEXT("Take this button off")))
						[Ghost(TEXT("x"), [this, Id]() { otg::keys::SetPad(Id, EKeys::Invalid); KeyAction.Reset(); Rebuild(); }, 12)]
					];
				W = K;
			}
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[W];
		}
		// (a key on another action too: both happen when it's pressed)
		TArray<FString> Notes;
		TArray<FKey> Every = Keys;
		if (Pad.IsValid()) Every.AddUnique(Pad);
		for (const FKey& K : Every)
		{
			const TArray<FString> Also = otg::keys::AlsoOn(K, Id);
			if (Also.Num()) Notes.Add(FString::Printf(TEXT("%s also: %s"), *otg::keys::KeyName(K), *FString::Join(Also, TEXT(", "))));
		}
		if (!Keys.Num()) Notes.Add(TEXT("No key"));
		H->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Para(FString::Join(Notes, TEXT("   ")), 12, KeyWarn)];
		if (Rows->NumSlots()) Rows->AddSlot().AutoHeight().Padding(0, 2)[Divider()];
		Rows->AddSlot().AutoHeight().Padding(0, 6)[H];
	}
	FSetCard Always;
	Always.Wide(Para(TEXT("A click on the ground or the map aims. In the free view W A S D, Q / E and Space fly and the right mouse button looks round. Esc opens the menu whatever the menu's key is."), 13, Soft), FMargin(0, 4));
	if (bPads) Always.Wide(Para(TEXT("On a gamepad the right stick swings: pull it back and push it through. The left stick aims. In the free view the left stick flies, the right one looks round and the D-pad goes up and down."), 13, Soft), FMargin(0, 4));
	FSetCard Round;
	Round.Wide(Rows, FMargin(0));
	return SetPage(SetHeader(TEXT("Key bindings"), TEXT("The keys used while you play. Click a key, then press the one you want there. Each action can have two") + FString(bPads ? TEXT(", and a gamepad button") : TEXT("")) + TEXT(". They take effect from the next round you start."),
			Button(TEXT("Back to the game's own keys"), [this]() { otg::keys::ResetAll(); KeyAction.Reset(); Rebuild(); }, 13)),
		{ Round.Make(TEXT("The round's keys")), Always.Make(TEXT("Always the same")) }, 1250.f, &KeysScroll);
}
