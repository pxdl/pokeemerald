#ifdef __APPLE__

#import <Cocoa/Cocoa.h>
#include "platform/macos_menu.h"
#include "platform/savestates.h"

@interface PokeemeraldMenuDelegate : NSObject <NSMenuDelegate>
@end

@implementation PokeemeraldMenuDelegate

// --- File menu ---
- (void)softReset:(id)sender { Platform_RequestSoftReset(); }
- (void)quit:(id)sender { Platform_RequestQuit(); }

// --- View menu ---
- (void)setScale1:(id)sender { Platform_SetScale(1); }
- (void)setScale2:(id)sender { Platform_SetScale(2); }
- (void)setScale3:(id)sender { Platform_SetScale(3); }
- (void)setScale4:(id)sender { Platform_SetScale(4); }
- (void)setScale5:(id)sender { Platform_SetScale(5); }
- (void)toggleFullscreen:(id)sender { Platform_ToggleFullscreen(); }
- (void)toggleFilter:(id)sender { Platform_ToggleFilter(); }
- (void)toggleVsync:(id)sender { Platform_ToggleVsync(); }
- (void)toggleWidescreen:(id)sender { Platform_ToggleWidescreen(); }
- (void)takeScreenshot:(id)sender { Platform_TakeScreenshot(); }

// --- Audio menu ---
- (void)toggleMute:(id)sender { Platform_ToggleMute(); }
- (void)volumeUp:(id)sender { Platform_SetVolume(Platform_GetVolume() + 0.1f); }
- (void)volumeDown:(id)sender { Platform_SetVolume(Platform_GetVolume() - 0.1f); }

// --- Speed menu ---
- (void)setSpeed1x:(id)sender { Platform_SetSpeed(1.0); }
- (void)setSpeed2x:(id)sender { Platform_SetSpeed(2.0); }
- (void)setSpeed5x:(id)sender { Platform_SetSpeed(5.0); }
- (void)setSpeed10x:(id)sender { Platform_SetSpeed(10.0); }

// --- Save states ---
- (void)saveState:(id)sender { Platform_SaveState(Platform_GetSaveStateSlot()); }
- (void)loadState:(id)sender { Platform_LoadState(Platform_GetSaveStateSlot()); }
- (void)nextSlot:(id)sender { Platform_SetSaveStateSlot(Platform_GetSaveStateSlot() + 1); }
- (void)prevSlot:(id)sender { Platform_SetSaveStateSlot(Platform_GetSaveStateSlot() - 1); }

// --- Emulation menu ---
- (void)togglePause:(id)sender { Platform_TogglePause(); }

// --- Debug menu ---
- (void)toggleDebugUI:(id)sender { Platform_ToggleDebugUI(); }

// --- Update checkmarks when menu opens ---
- (void)menuNeedsUpdate:(NSMenu *)menu
{
    for (NSMenuItem *item in menu.itemArray)
    {
        if (item.action == @selector(toggleFullscreen:))
            item.state = Platform_IsFullscreen() ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(toggleFilter:))
            item.title = Platform_IsFilterLinear() ? @"Filter: Bilinear" : @"Filter: Nearest";
        else if (item.action == @selector(toggleVsync:))
            item.state = Platform_IsVsyncEnabled() ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(toggleWidescreen:))
            item.state = Platform_IsWidescreen() ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(toggleMute:))
            item.state = Platform_IsMuted() ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(togglePause:))
            item.state = Platform_IsPaused() ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setScale1:))
            item.state = (!Platform_IsFullscreen() && Platform_GetScale() == 1) ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setScale2:))
            item.state = (!Platform_IsFullscreen() && Platform_GetScale() == 2) ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setScale3:))
            item.state = (!Platform_IsFullscreen() && Platform_GetScale() == 3) ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setScale4:))
            item.state = (!Platform_IsFullscreen() && Platform_GetScale() == 4) ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setScale5:))
            item.state = (!Platform_IsFullscreen() && Platform_GetScale() == 5) ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setSpeed1x:))
            item.state = (Platform_GetSpeed() == 1.0) ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setSpeed2x:))
            item.state = (Platform_GetSpeed() == 2.0) ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setSpeed5x:))
            item.state = (Platform_GetSpeed() == 5.0) ? NSControlStateValueOn : NSControlStateValueOff;
        else if (item.action == @selector(setSpeed10x:))
            item.state = (Platform_GetSpeed() == 10.0) ? NSControlStateValueOn : NSControlStateValueOff;
    }
}

@end

static NSMenu *createSubmenu(NSString *title, PokeemeraldMenuDelegate *delegate)
{
    NSMenu *menu = [[NSMenu alloc] initWithTitle:title];
    menu.delegate = delegate;
    menu.autoenablesItems = NO;
    return menu;
}

static NSMenuItem *addItem(NSMenu *menu, NSString *title, SEL action, NSString *key, id target)
{
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:key];
    item.target = target;
    item.enabled = YES;
    [menu addItem:item];
    return item;
}

void Platform_InstallMenuBar(void)
{
    @autoreleasepool {
        PokeemeraldMenuDelegate *delegate = [[PokeemeraldMenuDelegate alloc] init];
        // prevent deallocation
        static PokeemeraldMenuDelegate *sDelegate = nil;
        sDelegate = delegate;

        NSMenu *mainMenu = [[NSMenu alloc] init];

        // --- App menu ---
        {
            NSMenu *appMenu = createSubmenu(@"pokeemerald", delegate);
            addItem(appMenu, @"About pokeemerald", nil, @"", delegate);
            [appMenu addItem:[NSMenuItem separatorItem]];
            addItem(appMenu, @"Quit pokeemerald", @selector(quit:), @"q", delegate);

            NSMenuItem *appMenuItem = [[NSMenuItem alloc] init];
            appMenuItem.submenu = appMenu;
            [mainMenu addItem:appMenuItem];
        }

        // --- File menu ---
        {
            NSMenu *fileMenu = createSubmenu(@"File", delegate);
            addItem(fileMenu, @"Soft Reset", @selector(softReset:), @"r", delegate);
            [fileMenu addItem:[NSMenuItem separatorItem]];
            addItem(fileMenu, @"Screenshot", @selector(takeScreenshot:), @"", delegate);

            NSMenuItem *fileMenuItem = [[NSMenuItem alloc] initWithTitle:@"File" action:nil keyEquivalent:@""];
            fileMenuItem.submenu = fileMenu;
            [mainMenu addItem:fileMenuItem];
        }

        // --- View menu ---
        {
            NSMenu *viewMenu = createSubmenu(@"View", delegate);
            addItem(viewMenu, @"1x", @selector(setScale1:), @"1", delegate);
            addItem(viewMenu, @"2x", @selector(setScale2:), @"2", delegate);
            addItem(viewMenu, @"3x", @selector(setScale3:), @"3", delegate);
            addItem(viewMenu, @"4x", @selector(setScale4:), @"4", delegate);
            addItem(viewMenu, @"5x", @selector(setScale5:), @"5", delegate);
            [viewMenu addItem:[NSMenuItem separatorItem]];
            addItem(viewMenu, @"Fullscreen", @selector(toggleFullscreen:), @"\r", delegate)
                .keyEquivalentModifierMask = NSEventModifierFlagOption;
            addItem(viewMenu, @"Widescreen (F2)", @selector(toggleWidescreen:), @"", delegate);
            addItem(viewMenu, @"Filter: Nearest", @selector(toggleFilter:), @"", delegate);
            addItem(viewMenu, @"VSync", @selector(toggleVsync:), @"", delegate);

            NSMenuItem *viewMenuItem = [[NSMenuItem alloc] initWithTitle:@"View" action:nil keyEquivalent:@""];
            viewMenuItem.submenu = viewMenu;
            [mainMenu addItem:viewMenuItem];
        }

        // --- Audio menu ---
        {
            NSMenu *audioMenu = createSubmenu(@"Audio", delegate);
            addItem(audioMenu, @"Mute", @selector(toggleMute:), @"m", delegate);
            [audioMenu addItem:[NSMenuItem separatorItem]];
            addItem(audioMenu, @"Volume Up", @selector(volumeUp:), @"", delegate);
            addItem(audioMenu, @"Volume Down", @selector(volumeDown:), @"", delegate);

            NSMenuItem *audioMenuItem = [[NSMenuItem alloc] initWithTitle:@"Audio" action:nil keyEquivalent:@""];
            audioMenuItem.submenu = audioMenu;
            [mainMenu addItem:audioMenuItem];
        }

        // --- Speed menu ---
        {
            NSMenu *speedMenu = createSubmenu(@"Speed", delegate);
            addItem(speedMenu, @"1x (Normal)", @selector(setSpeed1x:), @"", delegate);
            addItem(speedMenu, @"2x", @selector(setSpeed2x:), @"", delegate);
            addItem(speedMenu, @"5x", @selector(setSpeed5x:), @"", delegate);
            addItem(speedMenu, @"10x", @selector(setSpeed10x:), @"", delegate);

            NSMenuItem *speedMenuItem = [[NSMenuItem alloc] initWithTitle:@"Speed" action:nil keyEquivalent:@""];
            speedMenuItem.submenu = speedMenu;
            [mainMenu addItem:speedMenuItem];
        }

        // --- Save States menu ---
        {
            NSMenu *stateMenu = createSubmenu(@"Save States", delegate);
            addItem(stateMenu, @"Save State", @selector(saveState:), @"", delegate);
            addItem(stateMenu, @"Load State", @selector(loadState:), @"", delegate);
            [stateMenu addItem:[NSMenuItem separatorItem]];
            addItem(stateMenu, @"Next Slot", @selector(nextSlot:), @"", delegate);
            addItem(stateMenu, @"Prev Slot", @selector(prevSlot:), @"", delegate);

            NSMenuItem *stateMenuItem = [[NSMenuItem alloc] initWithTitle:@"Save States" action:nil keyEquivalent:@""];
            stateMenuItem.submenu = stateMenu;
            [mainMenu addItem:stateMenuItem];
        }

        // --- Emulation menu ---
        {
            NSMenu *emuMenu = createSubmenu(@"Emulation", delegate);
            addItem(emuMenu, @"Pause", @selector(togglePause:), @"p", delegate)
                .keyEquivalentModifierMask = NSEventModifierFlagControl;

            NSMenuItem *emuMenuItem = [[NSMenuItem alloc] initWithTitle:@"Emulation" action:nil keyEquivalent:@""];
            emuMenuItem.submenu = emuMenu;
            [mainMenu addItem:emuMenuItem];
        }

        // --- Debug menu ---
        {
            NSMenu *debugMenu = createSubmenu(@"Debug", delegate);
            addItem(debugMenu, @"Toggle Debug UI (F1)", @selector(toggleDebugUI:), @"", delegate);

            NSMenuItem *debugMenuItem = [[NSMenuItem alloc] initWithTitle:@"Debug" action:nil keyEquivalent:@""];
            debugMenuItem.submenu = debugMenu;
            [mainMenu addItem:debugMenuItem];
        }

        [NSApp setMainMenu:mainMenu];
    }
}

#endif // __APPLE__
