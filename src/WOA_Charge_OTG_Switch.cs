using System;
using System.Diagnostics;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace WoaChargeOtgSwitch
{
    static class Native
    {
        public const uint GENERIC_READ = 0x80000000;
        public const uint GENERIC_WRITE = 0x40000000;
        public const uint FILE_SHARE_READ = 1;
        public const uint FILE_SHARE_WRITE = 2;
        public const uint OPEN_EXISTING = 3;
        public static readonly IntPtr INVALID_HANDLE_VALUE = new IntPtr(-1);

        public const uint IOCTL_LGE_SMB5_GET_STATUS = 0x88502000;
        public const uint IOCTL_LGE_SMB5_SET_MODE   = 0x88502004;

        public const uint LGE_USB_MODE_CHARGE   = 1;
        public const uint LGE_USB_MODE_OTG_HOST = 2;

        [StructLayout(LayoutKind.Sequential, Pack = 1)]
        public struct LGE_SMB5_SET_MODE_REQ
        {
            public uint Mode;
            public uint FastChargeMa;
            public uint UsbInputLimitMa;
            public uint FloatVoltageMv;
        }

        [StructLayout(LayoutKind.Sequential, Pack = 1)]
        public struct LGE_SMB5_STATUS
        {
            public uint ArbiterVersion;
            public uint ActiveMode;
            public uint MappedPeripherals;
            public uint LastSpmiStatus;
            public byte ChgrStatus1;
            public byte ChgrStatus2;
            public byte ChgrStatus7;
            public byte ChargingEnableCmd;
            public byte FastChargeCfg;
            public byte FloatVoltageCfg;
            public byte IclStatus;
            public byte PowerPathStatus;
            public byte OtgCmd;
            public byte ApsdResult;
            public byte UsbinRtSts;
            public byte UsbinCmdIl;
            public byte UsbinLimitCfg;
            public byte TypecMiscStatus;
            public byte TypecModeCfg;
            public byte ThermalFaultPaused;
            public uint WatchdogTicks;
        }

        [StructLayout(LayoutKind.Sequential)]
        public struct SYSTEM_POWER_STATUS
        {
            public byte ACLineStatus;
            public byte BatteryFlag;
            public byte BatteryLifePercent;
            public byte SystemStatusFlag;
            public uint BatteryLifeTime;
            public uint BatteryFullLifeTime;
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        public static extern IntPtr CreateFileW(
            string lpFileName, uint dwDesiredAccess, uint dwShareMode,
            IntPtr lpSecurityAttributes, uint dwCreationDisposition,
            uint dwFlagsAndAttributes, IntPtr hTemplateFile);

        [DllImport("kernel32.dll", SetLastError = true)]
        public static extern bool DeviceIoControl(
            IntPtr hDevice, uint dwIoControlCode,
            IntPtr lpInBuffer, uint nInBufferSize,
            IntPtr lpOutBuffer, uint nOutBufferSize,
            out uint lpBytesReturned, IntPtr lpOverlapped);

        [DllImport("kernel32.dll", SetLastError = true)]
        public static extern bool CloseHandle(IntPtr hObject);

        [DllImport("kernel32.dll")]
        public static extern bool GetSystemPowerStatus(out SYSTEM_POWER_STATUS lpSystemPowerStatus);

        [DllImport("user32.dll")]
        public static extern bool SetProcessDPIAware();

        [DllImport("user32.dll", SetLastError = true)]
        public static extern bool DestroyIcon(IntPtr hIcon);
    }

    #region CoreAudio COM Interop (Fixes LG G8 Windows Speaker 100%-or-0% Hardware Volume Bug)
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")]
    class MMDeviceEnumeratorCom { }

    [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDeviceEnumerator
    {
        [PreserveSig] int EnumAudioEndpoints(int dataFlow, int dwStateMask, out IntPtr ppDevices);
        [PreserveSig] int GetDefaultAudioEndpoint(int dataFlow, int role, out IMMDevice ppEndpoint);
        [PreserveSig] int GetDevice([MarshalAs(UnmanagedType.LPWStr)] string pwstrId, out IMMDevice ppDevice);
        [PreserveSig] int RegisterEndpointNotificationCallback(IntPtr pClient);
        [PreserveSig] int UnregisterEndpointNotificationCallback(IntPtr pClient);
    }

    [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDevice
    {
        [PreserveSig] int Activate(ref Guid iid, uint dwClsCtx, IntPtr pActivationParams, [MarshalAs(UnmanagedType.IUnknown)] out object ppInterface);
        [PreserveSig] int OpenPropertyStore(int stgmAccess, out IntPtr ppProperties);
        [PreserveSig] int GetId([MarshalAs(UnmanagedType.LPWStr)] out string ppstrId);
        [PreserveSig] int GetState(out int pdwState);
    }

    [ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioEndpointVolume
    {
        [PreserveSig] int RegisterControlChangeNotify(IntPtr pNotify);
        [PreserveSig] int UnregisterControlChangeNotify(IntPtr pNotify);
        [PreserveSig] int GetChannelCount(out uint pnChannelCount);
        [PreserveSig] int SetMasterVolumeLevel(float fLevelDB, ref Guid pguidEventContext);
        [PreserveSig] int SetMasterVolumeLevelScalar(float fLevel, ref Guid pguidEventContext);
        [PreserveSig] int GetMasterVolumeLevel(out float pfLevelDB);
        [PreserveSig] int GetMasterVolumeLevelScalar(out float pfLevel);
    }

    [ComImport, Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioSessionManager2
    {
        [PreserveSig] int GetAudioSessionControl(IntPtr AudioSessionGuid, uint StreamFlags, out IntPtr SessionControl);
        [PreserveSig] int GetSimpleAudioVolume(IntPtr AudioSessionGuid, uint StreamFlags, out ISimpleAudioVolume AudioVolume);
        [PreserveSig] int GetSessionEnumerator(out IAudioSessionEnumerator SessionEnum);
    }

    [ComImport, Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioSessionEnumerator
    {
        [PreserveSig] int GetCount(out int SessionCount);
        [PreserveSig] int GetSession(int SessionCount, [MarshalAs(UnmanagedType.IUnknown)] out object Session);
    }

    [ComImport, Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ISimpleAudioVolume
    {
        [PreserveSig] int SetMasterVolume(float fLevel, ref Guid EventContext);
        [PreserveSig] int GetMasterVolume(out float pfLevel);
        [PreserveSig] int SetMute([MarshalAs(UnmanagedType.Bool)] bool bMute, ref Guid EventContext);
        [PreserveSig] int GetMute([MarshalAs(UnmanagedType.Bool)] out bool pbMute);
    }

    static class CoreAudioVolumeFix
    {
        static Guid IID_IAudioEndpointVolume = new Guid("5CDF2C82-841E-4546-9722-0CF74078229A");
        static Guid IID_IAudioSessionManager2 = new Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F");
        static Guid EventCtx = new Guid("7E4B6C10-55A1-4F3A-9C1B-00004C474738");
        const uint CLSCTX_ALL = 23;

        public static bool SyncMasterToSessions(out float masterPct, out int sessionCount, out string err)
        {
            masterPct = -1f;
            sessionCount = 0;
            err = "";
            IMMDeviceEnumerator enumerator = null;
            IMMDevice dev = null;
            IAudioEndpointVolume epVol = null;
            IAudioSessionManager2 mgr = null;
            IAudioSessionEnumerator sEnum = null;

            try
            {
                enumerator = (IMMDeviceEnumerator)new MMDeviceEnumeratorCom();
                int hr = enumerator.GetDefaultAudioEndpoint(0 /*eRender*/, 1 /*eMultimedia*/, out dev);
                if (hr != 0 || dev == null) { err = "No default audio endpoint (hr=0x" + hr.ToString("X8") + ")"; return false; }

                object oVol;
                hr = dev.Activate(ref IID_IAudioEndpointVolume, CLSCTX_ALL, IntPtr.Zero, out oVol);
                if (hr != 0 || oVol == null) { err = "Activate IAudioEndpointVolume failed"; return false; }
                epVol = (IAudioEndpointVolume)oVol;

                float level;
                hr = epVol.GetMasterVolumeLevelScalar(out level);
                if (hr != 0) { err = "GetMasterVolumeLevelScalar failed"; return false; }
                if (level < 0f) level = 0f;
                if (level > 1f) level = 1f;
                masterPct = level * 100f;

                object oMgr;
                hr = dev.Activate(ref IID_IAudioSessionManager2, CLSCTX_ALL, IntPtr.Zero, out oMgr);
                if (hr != 0 || oMgr == null) { err = "Activate IAudioSessionManager2 failed"; return false; }
                mgr = (IAudioSessionManager2)oMgr;

                hr = mgr.GetSessionEnumerator(out sEnum);
                if (hr != 0 || sEnum == null) { err = "GetSessionEnumerator failed"; return false; }

                int count;
                sEnum.GetCount(out count);
                sessionCount = count;

                for (int i = 0; i < count; i++)
                {
                    object sessObj = null;
                    try
                    {
                        if (sEnum.GetSession(i, out sessObj) == 0 && sessObj != null)
                        {
                            ISimpleAudioVolume sav = sessObj as ISimpleAudioVolume;
                            if (sav != null)
                            {
                                float cur;
                                if (sav.GetMasterVolume(out cur) == 0)
                                {
                                    if (Math.Abs(cur - level) > 0.008f)
                                    {
                                        sav.SetMasterVolume(level, ref EventCtx);
                                    }
                                }
                            }
                        }
                    }
                    catch { }
                    finally
                    {
                        if (sessObj != null && Marshal.IsComObject(sessObj))
                            Marshal.ReleaseComObject(sessObj);
                    }
                }
                return true;
            }
            catch (Exception ex)
            {
                err = ex.Message;
                return false;
            }
            finally
            {
                if (sEnum != null) Marshal.ReleaseComObject(sEnum);
                if (mgr != null) Marshal.ReleaseComObject(mgr);
                if (epVol != null) Marshal.ReleaseComObject(epVol);
                if (dev != null) Marshal.ReleaseComObject(dev);
                if (enumerator != null) Marshal.ReleaseComObject(enumerator);
            }
        }

        static Icon BuildStatusIcon(int mode) // 0=battery, 1=charging lightning, 2=OTG 5V
        {
            using (var bmp = new Bitmap(32, 32))
            using (var g = Graphics.FromImage(bmp))
            {
                g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
                g.Clear(Color.Transparent);

                if (mode == 1)
                {
                    // Green battery body + bright yellow lightning bolt
                    using (var fill = new SolidBrush(Color.FromArgb(34, 197, 94)))
                    using (var pen = new Pen(Color.White, 2f))
                    {
                        g.FillRectangle(fill, 4, 7, 21, 18);
                        g.DrawRectangle(pen, 4, 7, 21, 18);
                        g.FillRectangle(Brushes.White, 25, 12, 3, 8);
                    }
                    PointF[] bolt = {
                        new PointF(16f, 8f), new PointF(10f, 17f), new PointF(15f, 17f),
                        new PointF(12f, 24f), new PointF(20f, 14f), new PointF(15f, 14f)
                    };
                    using (var yBrush = new SolidBrush(Color.FromArgb(255, 230, 40)))
                    {
                        g.FillPolygon(yBrush, bolt);
                    }
                }
                else if (mode == 2)
                {
                    // Blue OTG 5V badge
                    using (var fill = new SolidBrush(Color.FromArgb(37, 99, 235)))
                    using (var pen = new Pen(Color.White, 2f))
                    using (var f = new Font("Segoe UI", 8.5f, FontStyle.Bold))
                    {
                        g.FillEllipse(fill, 2, 2, 28, 28);
                        g.DrawEllipse(pen, 2, 2, 28, 28);
                        g.DrawString("OTG", f, Brushes.White, new PointF(3f, 8f));
                    }
                }
                else
                {
                    // Clean white/gray battery outline
                    using (var fill = new SolidBrush(Color.FromArgb(148, 163, 184)))
                    using (var pen = new Pen(Color.White, 2f))
                    {
                        g.FillRectangle(fill, 4, 7, 21, 18);
                        g.DrawRectangle(pen, 4, 7, 21, 18);
                        g.FillRectangle(Brushes.White, 25, 12, 3, 8);
                    }
                }

                IntPtr hIcon = bmp.GetHicon();
                try
                {
                    using (var tmp = Icon.FromHandle(hIcon))
                    {
                        return (Icon)tmp.Clone();
                    }
                }
                finally
                {
                    Native.DestroyIcon(hIcon);
                }
            }
        }

        public static void RunTrayDaemon()
        {
            bool createdNew;
            using (var mutex = new Mutex(true, @"Global\WoaLgG8VolFixDaemon", out createdNew))
            {
                if (!createdNew) return;

                var ctx = new ApplicationContext();
                int lastMode = -1;
                var tray = new NotifyIcon
                {
                    Icon = BuildStatusIcon(0),
                    Text = "LG G8 WOA: Dang khoi dong...",
                    Visible = true
                };

                var menu = new ContextMenuStrip();
                menu.Items.Add("Bat SAC PIN (USB Charge)", null, (s, e) => SwitchHelper.SwitchToCharge());
                menu.Items.Add("Bat CONG CHUYEN DL (5V OTG)", null, (s, e) => SwitchHelper.SwitchToOtg());
                menu.Items.Add(new ToolStripSeparator());
                menu.Items.Add("Mo bang dieu khien WOA Sac / OTG", null, (s, e) =>
                {
                    try { Process.Start(Application.ExecutablePath); } catch { }
                });
                menu.Items.Add("Thoat", null, (s, e) =>
                {
                    tray.Visible = false;
                    Application.ExitThread();
                });
                tray.ContextMenuStrip = menu;
                tray.DoubleClick += (s, e) =>
                {
                    try { Process.Start(Application.ExecutablePath); } catch { }
                };

                int tickCounter = 0;
                var t = new System.Windows.Forms.Timer { Interval = 180 };
                t.Tick += (s, e) =>
                {
                    float pct; int cnt; string err;
                    SyncMasterToSessions(out pct, out cnt, out err);

                    if ((tickCounter++ % 8) == 0)
                    {
                        Native.SYSTEM_POWER_STATUS ps;
                        Native.GetSystemPowerStatus(out ps);
                        string batPct = ps.BatteryLifePercent <= 100 ? ps.BatteryLifePercent + "%" : "?";

                        int newMode = 0;
                        string tip = "LG G8: Dung pin " + batPct + " | Loa=" + Math.Round(pct) + "%";

                        Native.LGE_SMB5_STATUS st;
                        int drvErr;
                        if (SwitchHelper.TryGetDriverStatus(out st, out drvErr))
                        {
                            bool vbus = (st.UsbinRtSts & 0x10) != 0;
                            bool otg = (st.OtgCmd & 0x01) != 0;
                            int stg = st.ChgrStatus1 & 7;
                            bool charging = vbus && (stg >= 1 && stg <= 5);
                            if (otg || st.ActiveMode == 2)
                            {
                                newMode = 2;
                                tip = "LG G8: OTG 5V Host | Pin " + batPct;
                            }
                            else if (charging || (vbus && st.ActiveMode == 1))
                            {
                                newMode = 1;
                                tip = "LG G8: DANG SAC (" + batPct + ") | ICL=" + (st.IclStatus * 50) + "mA";
                            }
                        }

                        if (newMode != lastMode)
                        {
                            Icon old = tray.Icon;
                            tray.Icon = BuildStatusIcon(newMode);
                            if (old != null) old.Dispose();
                            lastMode = newMode;
                        }
                        if (tip.Length > 63) tip = tip.Substring(0, 63);
                        tray.Text = tip;
                    }
                };
                t.Start();

                Application.Run(ctx);
                tray.Visible = false;
                if (tray.Icon != null) tray.Icon.Dispose();
            }
        }
    }
    #endregion

    class SwitchHelper
    {
        const string UrsKey = @"SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0597\0\Device Parameters";
        const string RunKey = @"SOFTWARE\Microsoft\Windows\CurrentVersion\Run";
        const string RunVal = "WoaLgG8VolFix";

        public static void RunCmd(string exe, string args, int timeoutMs = 8000)
        {
            try
            {
                var psi = new ProcessStartInfo(exe, args)
                {
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    WindowStyle = ProcessWindowStyle.Hidden
                };
                using (var p = Process.Start(psi))
                {
                    if (p != null) p.WaitForExit(timeoutMs);
                }
            }
            catch { }
        }

        public static int GetUrsRoleMode()
        {
            try
            {
                using (var k = Registry.LocalMachine.OpenSubKey(UrsKey, false))
                {
                    if (k != null)
                    {
                        object v = k.GetValue("RoleSwitchMode");
                        if (v is int) return (int)v;
                    }
                }
            }
            catch { }
            return -1;
        }

        public static void SetUrsRoleMode(int mode)
        {
            try
            {
                using (var k = Registry.LocalMachine.CreateSubKey(UrsKey))
                {
                    if (k != null) k.SetValue("RoleSwitchMode", mode, RegistryValueKind.DWord);
                }
            }
            catch { }
            RunCmd("pnputil.exe", "/restart-device \"ACPI\\QCOM0597\\0\"");
        }

        public static bool IsVolFixRunning()
        {
            Mutex m;
            if (Mutex.TryOpenExisting(@"Global\WoaLgG8VolFixDaemon", out m))
            {
                m.Dispose();
                return true;
            }
            return false;
        }

        public static void EnsureVolFixDaemonAndAutorun(bool enable)
        {
            try
            {
                using (var k = Registry.CurrentUser.CreateSubKey(RunKey))
                {
                    if (k != null)
                    {
                        if (enable) k.SetValue(RunVal, "\"" + Application.ExecutablePath + "\" --volfix", RegistryValueKind.String);
                        else k.DeleteValue(RunVal, false);
                    }
                }
            }
            catch { }

            if (enable && !IsVolFixRunning())
            {
                try
                {
                    Process.Start(new ProcessStartInfo(Application.ExecutablePath, "--volfix")
                    {
                        UseShellExecute = true
                    });
                }
                catch { }
            }
        }

        public static bool TryGetDriverStatus(out Native.LGE_SMB5_STATUS st, out int winErr)
        {
            st = new Native.LGE_SMB5_STATUS();
            winErr = 0;
            IntPtr h = Native.CreateFileW(
                @"\\.\LgeSmb5Charger",
                Native.GENERIC_READ | Native.GENERIC_WRITE,
                Native.FILE_SHARE_READ | Native.FILE_SHARE_WRITE,
                IntPtr.Zero, Native.OPEN_EXISTING, 0, IntPtr.Zero);

            if (h == Native.INVALID_HANDLE_VALUE)
            {
                winErr = Marshal.GetLastWin32Error();
                return false;
            }

            int sz = Marshal.SizeOf(typeof(Native.LGE_SMB5_STATUS));
            IntPtr buf = Marshal.AllocHGlobal(sz);
            try
            {
                uint ret;
                bool ok = Native.DeviceIoControl(h, Native.IOCTL_LGE_SMB5_GET_STATUS, IntPtr.Zero, 0, buf, (uint)sz, out ret, IntPtr.Zero);
                if (!ok) { winErr = Marshal.GetLastWin32Error(); return false; }
                st = (Native.LGE_SMB5_STATUS)Marshal.PtrToStructure(buf, typeof(Native.LGE_SMB5_STATUS));
                return true;
            }
            finally
            {
                Marshal.FreeHGlobal(buf);
                Native.CloseHandle(h);
            }
        }

        public static bool SetDriverMode(uint usbMode, out int winErr)
        {
            winErr = 0;
            IntPtr h = Native.CreateFileW(
                @"\\.\LgeSmb5Charger",
                Native.GENERIC_READ | Native.GENERIC_WRITE,
                Native.FILE_SHARE_READ | Native.FILE_SHARE_WRITE,
                IntPtr.Zero, Native.OPEN_EXISTING, 0, IntPtr.Zero);

            if (h == Native.INVALID_HANDLE_VALUE)
            {
                winErr = Marshal.GetLastWin32Error();
                return false;
            }

            var req = new Native.LGE_SMB5_SET_MODE_REQ
            {
                Mode = usbMode,
                FastChargeMa = 2000,
                UsbInputLimitMa = 1800,
                FloatVoltageMv = 4380
            };
            int sz = Marshal.SizeOf(typeof(Native.LGE_SMB5_SET_MODE_REQ));
            IntPtr buf = Marshal.AllocHGlobal(sz);
            try
            {
                Marshal.StructureToPtr(req, buf, false);
                uint ret;
                bool ok = Native.DeviceIoControl(h, Native.IOCTL_LGE_SMB5_SET_MODE, buf, (uint)sz, IntPtr.Zero, 0, out ret, IntPtr.Zero);
                if (!ok) winErr = Marshal.GetLastWin32Error();
                return ok;
            }
            finally
            {
                Marshal.FreeHGlobal(buf);
                Native.CloseHandle(h);
            }
        }

        public static void ApplyBrightness(int pct)
        {
            RunCmd("powershell.exe",
                "-NoProfile -WindowStyle Hidden -Command " +
                "\"(Get-WmiObject -Namespace root/WMI -Class WmiMonitorBrightnessMethods).WmiSetBrightness(1," + pct + ")\"");
        }

        public static bool IsAdmin()
        {
            try
            {
                var id = System.Security.Principal.WindowsIdentity.GetCurrent();
                var p = new System.Security.Principal.WindowsPrincipal(id);
                return p.IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
            }
            catch { return false; }
        }

        public static string SwitchToCharge()
        {
            if (!IsAdmin())
            {
                try
                {
                    var p = Process.Start(new ProcessStartInfo(Application.ExecutablePath, "--charge") { Verb = "runas", UseShellExecute = true });
                    if (p != null) p.WaitForExit(10000);
                }
                catch { }
            }
            SetUrsRoleMode(2);
            int err;
            if (!SetDriverMode(Native.LGE_USB_MODE_CHARGE, out err))
            {
                RunCmd("sc.exe", "start LgeSmb5Charger");
                if (!SetDriverMode(Native.LGE_USB_MODE_CHARGE, out err))
                    return "Da bat URS USB Charge (Role=2). Driver Err=" + err;
            }
            return "DA BAT CHE DO SAC PIN (USB-C Charge 4.38V / 2000mA)!";
        }

        public static string SwitchToOtg()
        {
            if (!IsAdmin())
            {
                try
                {
                    var p = Process.Start(new ProcessStartInfo(Application.ExecutablePath, "--otg") { Verb = "runas", UseShellExecute = true });
                    if (p != null) p.WaitForExit(10000);
                }
                catch { }
            }
            int err;
            SetDriverMode(Native.LGE_USB_MODE_OTG_HOST, out err);
            SetUrsRoleMode(1);
            return "DA BAT CONG CHUYEN DU LIEU (5V OTG Host Mode)!";
        }
    }

    class MainForm : Form
    {
        TextBox txtStatus;
        Button btnCharge, btnOtg, btnBright, btnVolFix, btnRefresh;
        System.Windows.Forms.Timer timer;

        public MainForm()
        {
            Text = "LG G8 (alphaplus) - WOA Sac, OTG, Do Sang & Am Luong";
            ClientSize = new Size(580, 520);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            BackColor = Color.FromArgb(24, 26, 32);
            ForeColor = Color.White;

            var title = new Label
            {
                Text = "LG G8 ThinQ (WOA) - Dieu Khien & Telemetry",
                Font = new Font("Segoe UI", 12, FontStyle.Bold),
                ForeColor = Color.FromArgb(120, 200, 255),
                Location = new Point(16, 12),
                Size = new Size(548, 28)
            };

            txtStatus = new TextBox
            {
                Multiline = true,
                ReadOnly = true,
                ScrollBars = ScrollBars.Vertical,
                Font = new Font("Consolas", 9, FontStyle.Regular),
                BackColor = Color.FromArgb(34, 38, 46),
                ForeColor = Color.FromArgb(230, 235, 240),
                Location = new Point(16, 46),
                Size = new Size(548, 270),
                BorderStyle = BorderStyle.FixedSingle
            };

            btnCharge = new Button
            {
                Text = "BAT SAC PIN (USB Charge)",
                Font = new Font("Segoe UI", 10, FontStyle.Bold),
                BackColor = Color.FromArgb(34, 139, 84),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(16, 326),
                Size = new Size(266, 60)
            };
            btnCharge.Click += (s, e) => { string msg = SwitchHelper.SwitchToCharge(); RefreshStatus(msg); };

            btnOtg = new Button
            {
                Text = "BAT CONG CHUYEN DL (OTG)",
                Font = new Font("Segoe UI", 10, FontStyle.Bold),
                BackColor = Color.FromArgb(38, 108, 198),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(298, 326),
                Size = new Size(266, 60)
            };
            btnOtg.Click += (s, e) => { string msg = SwitchHelper.SwitchToOtg(); RefreshStatus(msg); };

            btnVolFix = new Button
            {
                Text = "Bat Fix Am Luong Loa (0-100%)",
                Font = new Font("Segoe UI", 10, FontStyle.Bold),
                BackColor = Color.FromArgb(126, 68, 186),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(16, 396),
                Size = new Size(548, 44)
            };
            btnVolFix.Click += (s, e) =>
            {
                SwitchHelper.EnsureVolFixDaemonAndAutorun(true);
                float pct; int cnt; string err;
                CoreAudioVolumeFix.SyncMasterToSessions(out pct, out cnt, out err);
                RefreshStatus("Da bat Fix Am Luong Loa & tu chay cung Windows!");
            };

            btnBright = new Button
            {
                Text = "Do Sang 25% (Tiet Kiem Pin)",
                Font = new Font("Segoe UI", 10, FontStyle.Bold),
                BackColor = Color.FromArgb(186, 110, 28),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(16, 450),
                Size = new Size(360, 44)
            };
            btnBright.Click += (s, e) => { SwitchHelper.ApplyBrightness(25); RefreshStatus("Da dat do sang ve 25%."); };

            btnRefresh = new Button
            {
                Text = "Lam Moi",
                Font = new Font("Segoe UI", 10, FontStyle.Bold),
                BackColor = Color.FromArgb(65, 70, 82),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(390, 450),
                Size = new Size(174, 44)
            };
            btnRefresh.Click += (s, e) => RefreshStatus(null);

            Controls.AddRange(new Control[] { title, txtStatus, btnCharge, btnOtg, btnVolFix, btnBright, btnRefresh });

            timer = new System.Windows.Forms.Timer { Interval = 2500 };
            timer.Tick += (s, e) => RefreshStatus(null);
            timer.Start();

            SwitchHelper.EnsureVolFixDaemonAndAutorun(true);
            RefreshStatus(null);
        }

        static string ChgStage(int s)
        {
            switch (s & 7)
            {
                case 0: return "Inhibit";
                case 1: return "Trickle";
                case 2: return "Pre-Charge";
                case 3: return "Fast-Charge(CC)";
                case 4: return "Taper(CV)";
                case 5: return "Full/Term";
                case 6: return "Pause";
                default: return "Disabled";
            }
        }

        void RefreshStatus(string banner)
        {
            Native.SYSTEM_POWER_STATUS ps;
            Native.GetSystemPowerStatus(out ps);
            string batPct = ps.BatteryLifePercent <= 100 ? ps.BatteryLifePercent + "%" : "?";
            string acStr = ps.ACLineStatus == 1 ? "Dang cam sac (AC)" : "Dung pin";

            int urs = SwitchHelper.GetUrsRoleMode();
            string ursStr = urs == 2 ? "2 (Function/Sac)" : (urs == 1 ? "1 (Host/OTG)" : urs.ToString());

            float volPct; int sessCnt; string volErr;
            bool volOk = CoreAudioVolumeFix.SyncMasterToSessions(out volPct, out sessCnt, out volErr);
            bool daemonOn = SwitchHelper.IsVolFixRunning();

            Native.LGE_SMB5_STATUS st;
            int err;
            string info = "";
            if (!string.IsNullOrEmpty(banner)) info += ">> " + banner + "\r\n";
            info += "Pin Windows  : " + batPct + " | " + acStr + " | Admin=" + (SwitchHelper.IsAdmin() ? "YES" : "NO") + "\r\n";
            info += "URS RoleMode : " + ursStr + "\r\n";
            info += "Fix Am Luong : " + (daemonOn ? "BAT" : "TAT") +
                    (volOk ? (" (Master=" + Math.Round(volPct) + "%, App=" + sessCnt + ")") : (" (" + volErr + ")")) + "\r\n";

            if (SwitchHelper.TryGetDriverStatus(out st, out err))
            {
                string drvMode = st.ActiveMode == 1 ? "CHARGE" : (st.ActiveMode == 2 ? "OTG_5V" : "PASSIVE");
                bool vbus = (st.UsbinRtSts & 0x10) != 0;
                bool otg = (st.OtgCmd & 0x01) != 0;
                info += "Driver SMB5  : RUNNING (" + drvMode + ") | ArbVer=0x" + st.ArbiterVersion.ToString("X") + " | PIDs=0x" + st.MappedPeripherals.ToString("X") + "\r\n";
                info += "SPMI Status  : LastErr=" + st.LastSpmiStatus + " | Chgr1=0x" + st.ChgrStatus1.ToString("X2") + " (" + ChgStage(st.ChgrStatus1) + ") | Chgr2=0x" + st.ChgrStatus2.ToString("X2") + " | Chgr7=0x" + st.ChgrStatus7.ToString("X2") + "\r\n";
                info += "Cmd/Enable   : EnCmd=0x" + st.ChargingEnableCmd.ToString("X2") + " | PwrPath=0x" + st.PowerPathStatus.ToString("X2") + " | OtgCmd=0x" + st.OtgCmd.ToString("X2") + " (" + (otg ? "BAT" : "TAT") + ")\r\n";
                info += "USBIN/TypeC  : Rt=0x" + st.UsbinRtSts.ToString("X2") + " (VBUS=" + (vbus ? "CO" : "KHONG") + ") | CmdIL=0x" + st.UsbinCmdIl.ToString("X2") + " | APSD=0x" + st.ApsdResult.ToString("X2") + "\r\n";
                info += "TypeC Misc   : Misc=0x" + st.TypecMiscStatus.ToString("X2") + " | ModeCfg=0x" + st.TypecModeCfg.ToString("X2") + "\r\n";
                info += "Dong/Ap      : FCC=" + (st.FastChargeCfg * 50) + "mA | ICL=" + (st.IclStatus * 50) + "mA | Limit=" + (st.UsbinLimitCfg * 50) + "mA | FV=" + (3600 + st.FloatVoltageCfg * 10) + "mV\r\n";
                info += "Watchdog     : Tick #" + st.WatchdogTicks + (st.ThermalFaultPaused != 0 ? " [PAUSED: TEMP/OV]" : " [OK]");
            }
            else
            {
                info += "Driver SMB5  : LOI DOC IOCTL (Err=" + err + ")\r\n";
            }

            txtStatus.Text = info;
        }
    }

    static class Program
    {
        [STAThread]
        static void Main(string[] args)
        {
            Native.SetProcessDPIAware();
            if (args.Length > 0)
            {
                string a = args[0].ToLowerInvariant();
                if (a == "--charge")   { SwitchHelper.SwitchToCharge(); return; }
                if (a == "--otg")      { SwitchHelper.SwitchToOtg(); return; }
                if (a == "--bright25") { SwitchHelper.ApplyBrightness(25); return; }
                if (a == "--volfix")   { CoreAudioVolumeFix.RunTrayDaemon(); return; }
                if (a == "--voltest")
                {
                    float pct; int cnt; string err;
                    bool ok = CoreAudioVolumeFix.SyncMasterToSessions(out pct, out cnt, out err);
                    Console.WriteLine("VOLTEST ok={0} master={1:F1}% sessions={2} err={3}", ok, pct, cnt, err);
                    return;
                }
            }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
        }
    }
}
