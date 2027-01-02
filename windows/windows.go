package main

import (
	"fmt"
	"log"
	"os"
	"path/filepath"
	"sync"
	"syscall"
	"unsafe"

	"github.com/wailsapp/go-webview2/pkg/edge"
	"golang.org/x/sys/windows"
)

var (
	user32   = windows.NewLazySystemDLL("user32.dll")
	kernel32 = windows.NewLazySystemDLL("kernel32.dll")
	dwmapi   = windows.NewLazySystemDLL("dwmapi.dll")

	pGetMessage = user32.NewProc("GetMessageW")
	pPeek       = user32.NewProc("PeekMessageW")
	pTranslate  = user32.NewProc("TranslateMessage")
	pDispatch   = user32.NewProc("DispatchMessageW")
	pPost       = user32.NewProc("PostMessageW")
	pDefProc    = user32.NewProc("DefWindowProcW")
	pRegister   = user32.NewProc("RegisterClassExW")
	pCreate     = user32.NewProc("CreateWindowExW")
	pDestroy    = user32.NewProc("DestroyWindow")
	pShow       = user32.NewProc("ShowWindow")
	pSetPos     = user32.NewProc("SetWindowPos")
	pForeground = user32.NewProc("SetForegroundWindow")
	pFind       = user32.NewProc("FindWindowW")
	pQuit       = user32.NewProc("PostQuitMessage")
	pEnumMon    = user32.NewProc("EnumDisplayMonitors")
	pMonInfo    = user32.NewProc("GetMonitorInfoW")
	pDpiCtx     = user32.NewProc("SetProcessDpiAwarenessContext")
	pDpi        = user32.NewProc("GetDpiForSystem")
	pLoadImage  = user32.NewProc("LoadImageW")
	pLoadCursor = user32.NewProc("LoadCursorW")
	pKeepAwake  = kernel32.NewProc("SetThreadExecutionState")
	pDwmAttr    = dwmapi.NewProc("DwmSetWindowAttribute")
)

type msg struct {
	Hwnd           uintptr
	Message        uint32
	WParam, LParam uintptr
	Time           uint32
	Pt             point
	_              uint32
}

type wndClass struct {
	Size, Style        uint32
	Proc               uintptr
	ClsExtra, WndExtra int32
	Inst, Icon, Cursor uintptr
	Bg                 uintptr
	Menu, Name         *uint16
	IconSm             uintptr
}

// Monitor in pixels, with primary at 0,0
type Monitor struct {
	X int `json:"x"`
	Y int `json:"y"`
	W int `json:"w"`
	H int `json:"h"`
}

type window struct {
	hwnd uintptr
	web  *edge.Chromium
	mon  Monitor
}

const wmTask = 0x8000 + 7

var (
	controlWin *window
	screenWins []*window
	tasks      struct {
		sync.Mutex
		l []func()
	}
	byHwnd = map[uintptr]*window{}
	uiUp   bool
)

func u16(s string) *uint16 { p, _ := windows.UTF16PtrFromString(s); return p }
func ptr(s string) uintptr { return uintptr(unsafe.Pointer(u16(s))) }
func neg(v int) uintptr    { return uintptr(int64(v)) }

// onUI runs a function on the window thread.
func onUI(f func()) {
	tasks.Lock()
	tasks.l = append(tasks.l, f)
	tasks.Unlock()
	if controlWin != nil {
		pPost.Call(controlWin.hwnd, wmTask, 0, 0)
	}
}

func runTasks() {
	for {
		tasks.Lock()
		if len(tasks.l) == 0 {
			tasks.Unlock()
			return
		}
		f := tasks.l[0]
		tasks.l = tasks.l[1:]
		tasks.Unlock()
		f()
	}
}

func alreadyOpen() bool {
	h, _, _ := pFind.Call(ptr("PuenteControl"), 0)
	if h != 0 {
		pShow.Call(h, 9)
		pForeground.Call(h)
	}
	return h != 0
}

var cbMon = syscall.NewCallback(func(h, _, _ uintptr, l *[]Monitor) uintptr {
	var i struct {
		Size       uint32
		Mon, Work  [4]int32
		Flags      uint32
	}
	i.Size = uint32(unsafe.Sizeof(i))
	pMonInfo.Call(h, uintptr(unsafe.Pointer(&i)))
	m := Monitor{int(i.Mon[0]), int(i.Mon[1]), int(i.Mon[2] - i.Mon[0]), int(i.Mon[3] - i.Mon[1])}
	if i.Flags&1 != 0 {
		*l = append([]Monitor{m}, *l...)
	} else {
		*l = append(*l, m)
	}
	return 1
})

func monitors() []Monitor {
	l := new([]Monitor)
	pEnumMon.Call(0, 0, cbMon, uintptr(unsafe.Pointer(l)))
	return *l
}

func wndProc(h uintptr, m uint32, w, l uintptr) uintptr {
	v := byHwnd[h]
	switch m {
	case wmTask:
		if uiUp {
			runTasks()
		}
		return 0
	case 0x031D: // WM_CLIPBOARDUPDATE
		onClipboardUpdate()
		return 0
	case 0x0005: // WM_SIZE
		if v != nil && v.web != nil && w != 1 {
			v.web.Resize()
		}
		return 0
	case 0x0010: // WM_CLOSE
		if v != nil && v == controlWin {
			pQuit.Call(0)
		}
		return 0 // screens only close on disconnect
	}
	r, _, _ := pDefProc.Call(h, uintptr(m), w, l)
	return r
}

func createWindow(className, title string, ex, style uint32, x, y, w, h int, url string) *window {
	hw, _, e := pCreate.Call(uintptr(ex), ptr(className), ptr(title), uintptr(style), neg(x), neg(y), uintptr(w), uintptr(h), 0, 0, 0, 0)
	if hw == 0 {
		log.Print("window: ", e)
		return nil
	}
	if clipOnly {
		return &window{hwnd: hw}
	}
	v := &window{hwnd: hw, web: edge.NewChromium()}
	byHwnd[hw] = v
	v.web.SetErrorCallback(func(err error) { log.Print("webview: ", err) })
	v.web.DataPath = filepath.Join(dataDir, "web")
	v.web.AdditionalBrowserArgs = []string{"--disable-background-timer-throttling", "--disable-renderer-backgrounding", "--disable-backgrounding-occluded-windows",
		"--disable-features=CalculateNativeWinOcclusion,msSmartScreenProtection", "--autoplay-policy=no-user-gesture-required"}
	if hiddenMode {
		v.web.DataPath += "-tests"
		v.web.AdditionalBrowserArgs = append(v.web.AdditionalBrowserArgs, "--use-fake-device-for-media-stream")
	}
	v.web.SetPermission(edge.CoreWebView2PermissionKindCamera, edge.CoreWebView2PermissionStateAllow)
	v.web.SetPermission(edge.CoreWebView2PermissionKindMicrophone, edge.CoreWebView2PermissionStateAllow)
	v.web.Embed(hw)
	if s, err := v.web.GetSettings(); err == nil {
		s.PutAreDefaultContextMenusEnabled(false)
		s.PutIsStatusBarEnabled(false)
		s.PutIsZoomControlEnabled(false)
	}
	v.web.SetBackgroundColour(0, 0, 0, 255)
	v.web.Resize()
	v.web.Show() // created while the window is still hidden and, unless told, it won't paint
	v.web.Navigate(url)
	return v
}

func openScreens(mons []Monitor) {
	closeScreens()
	for i, m := range mons {
		x, ex := m.X, uint32(0x80|0x8) // TOOLWINDOW: out of Alt+Tab; TOPMOST: above the taskbar
		if hiddenMode {
			x, ex = m.X-30000, 0x80|0x08000000
		}
		v := createWindow("PuentePantalla", fmt.Sprintf("Puente %d", i+1), ex, 0x80000000|0x02000000, x, m.Y, m.W, m.H, fmt.Sprintf("%s/screen?n=%d&k=%s&muted=%t", baseURL, i, token, hiddenMode))
		if v == nil {
			continue
		}
		v.mon = m
		screenWins = append(screenWins, v)
		if hiddenMode {
			pShow.Call(v.hwnd, 4)
		}
	}
	if app.input.onArch() {
		showScreens(true)
	}
	pKeepAwake.Call(0x80000000 | 2 | 1)
}

func showScreens(on bool) {
	for _, v := range screenWins {
		if on {
			pSetPos.Call(v.hwnd, ^uintptr(0), neg(v.mon.X), neg(v.mon.Y), uintptr(v.mon.W), uintptr(v.mon.H), 0x40|0x10)
		} else {
			pShow.Call(v.hwnd, 0)
		}
	}
	if on && len(screenWins) > 0 {
		pForeground.Call(screenWins[0].hwnd)
	} else if controlWin != nil && !on {
		pShow.Call(controlWin.hwnd, 9)
		pForeground.Call(controlWin.hwnd)
	}
}

func closeScreens() {
	for _, v := range screenWins {
		v.web.Navigate("about:blank") // stops video and camera even if the browser takes time to close
		v.web.ShuttingDown()
		delete(byHwnd, v.hwnd)
		pDestroy.Call(v.hwnd)
	}
	screenWins = nil
	pKeepAwake.Call(0x80000000)
}

func runWindows() {
	pDpiCtx.Call(^uintptr(3)) // per-monitor, v2
	arrow, _, _ := pLoadCursor.Call(0, 32512)
	exe, _ := os.Executable()
	icon, _, _ := pLoadImage.Call(0, ptr(filepath.Join(filepath.Dir(exe), "legacy.ico")), 1, 0, 0, 0x10|0x40)
	cb := syscall.NewCallback(wndProc)
	for _, n := range []string{"PuenteControl", "PuentePantalla"} {
		c := wndClass{Proc: cb, Name: u16(n), Icon: icon, IconSm: icon, Cursor: arrow}
		c.Size = uint32(unsafe.Sizeof(c))
		b, _, _ := windows.NewLazySystemDLL("gdi32.dll").NewProc("GetStockObject").Call(4)
		c.Bg = b
		pRegister.Call(uintptr(unsafe.Pointer(&c)))
	}
	d, _, _ := pDpi.Call()
	w, h := 440*int(d)/96, 560*int(d)/96
	m := append(monitors(), Monitor{W: 1920, H: 1080})[0]
	x := m.X + (m.W-w)/2
	if hiddenMode {
		x -= 30000
	}
	controlWin = createWindow("PuenteControl", "Puente", 0, 0x00CA0000, x, m.Y+(m.H-h)/2, w, h, baseURL+"/control?k="+token)
	if controlWin == nil {
		return
	}
	dark := uint32(1)
	pDwmAttr.Call(controlWin.hwnd, 20, uintptr(unsafe.Pointer(&dark)), 4)
	if hiddenMode {
		pShow.Call(controlWin.hwnd, 4)
	} else {
		pShow.Call(controlWin.hwnd, 1)
		pForeground.Call(controlWin.hwnd)
	}
	pListenClip.Call(controlWin.hwnd)
	uiUp = true
	runTasks()
	var g msg
	for {
		if r, _, _ := pGetMessage.Call(uintptr(unsafe.Pointer(&g)), 0, 0, 0); int32(r) <= 0 {
			return
		}
		pTranslate.Call(uintptr(unsafe.Pointer(&g)))
		pDispatch.Call(uintptr(unsafe.Pointer(&g)))
	}
}
