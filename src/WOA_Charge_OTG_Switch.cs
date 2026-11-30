using System;
using System.Diagnostics;
using System.Drawing;
using System.Runtime.InteropServices;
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
    }

    class SwitchHelper
    {
        const string UrsKey = @"SYSTEM\CurrentControlSet\Enum\ACPI\QCOM0597\0\Device Parameters";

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

        public static string SwitchToCharge()
        {
            SetUrsRoleMode(2); // Function / Device
            int err;
            if (!SetDriverMode(Native.LGE_USB_MODE_CHARGE, out err))
            {
                RunCmd("sc.exe", "start LgeSmb5Charger");
                if (!SetDriverMode(Native.LGE_USB_MODE_CHARGE, out err))
                    return "Da bat URS USB Charge (Role=2). Luu y: Driver LgeSmb5Charger chua chay (Err=" + err + ").";
            }
            return "DA BAT CHE DO SAC PIN (USB-C Charge 4.38V / 2000mA)!";
        }

        public static string SwitchToOtg()
        {
            int err;
            SetDriverMode(Native.LGE_USB_MODE_OTG_HOST, out err);
            SetUrsRoleMode(1); // Host / OTG
            return "DA BAT CONG CHUYEN DU LIEU (5V OTG Host Mode)!";
        }
    }

    class MainForm : Form
    {
        Label lblStatus;
        Button btnCharge, btnOtg, btnBright, btnRefresh;
        Timer timer;

        public MainForm()
        {
            Text = "LG G8 (alphaplus) - WOA Sac Pin & Cong Chuyen OTG";
            ClientSize = new Size(560, 420);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            BackColor = Color.FromArgb(24, 26, 32);
            ForeColor = Color.White;

            var title = new Label
            {
                Text = "LG G8 ThinQ (PM8150B SMB5) - Che Do USB-C",
                Font = new Font("Segoe UI", 13, FontStyle.Bold),
                ForeColor = Color.FromArgb(120, 200, 255),
                Location = new Point(18, 14),
                Size = new Size(524, 30)
            };

            lblStatus = new Label
            {
                Font = new Font("Consolas", 10, FontStyle.Regular),
                BackColor = Color.FromArgb(34, 38, 46),
                ForeColor = Color.FromArgb(230, 235, 240),
                Location = new Point(18, 52),
                Size = new Size(524, 205),
                Padding = new Padding(10),
                BorderStyle = BorderStyle.FixedSingle
            };

            btnCharge = new Button
            {
                Text = "BAT SAC PIN\n(USB-C Charge)",
                Font = new Font("Segoe UI", 11, FontStyle.Bold),
                BackColor = Color.FromArgb(34, 139, 84),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(18, 272),
                Size = new Size(254, 64)
            };
            btnCharge.Click += (s, e) => { string msg = SwitchHelper.SwitchToCharge(); RefreshStatus(msg); };

            btnOtg = new Button
            {
                Text = "BAT CONG CHUYEN DL\n(5V OTG Host / Hub)",
                Font = new Font("Segoe UI", 11, FontStyle.Bold),
                BackColor = Color.FromArgb(38, 108, 198),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(288, 272),
                Size = new Size(254, 64)
            };
            btnOtg.Click += (s, e) => { string msg = SwitchHelper.SwitchToOtg(); RefreshStatus(msg); };

            btnBright = new Button
            {
                Text = "Do Sang 25% (Tiet Kiem Pin)",
                Font = new Font("Segoe UI", 10, FontStyle.Bold),
                BackColor = Color.FromArgb(186, 110, 28),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(18, 350),
                Size = new Size(340, 46)
            };
            btnBright.Click += (s, e) => { SwitchHelper.ApplyBrightness(25); RefreshStatus("Da dat do sang ve 25%."); };

            btnRefresh = new Button
            {
                Text = "Lam Moi",
                Font = new Font("Segoe UI", 10, FontStyle.Bold),
                BackColor = Color.FromArgb(65, 70, 82),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(372, 350),
                Size = new Size(170, 46)
            };
            btnRefresh.Click += (s, e) => RefreshStatus(null);

            Controls.AddRange(new Control[] { title, lblStatus, btnCharge, btnOtg, btnBright, btnRefresh });

            timer = new Timer { Interval = 2500 };
            timer.Tick += (s, e) => RefreshStatus(null);
            timer.Start();

            RefreshStatus(null);
        }

        static string ChgStage(int s)
        {
            switch (s & 7)
            {
                case 0: return "Inhibit";
                case 1: return "Trickle";
                case 2: return "Pre-Charge";
                case 3: return "Fast-Charge (CC)";
                case 4: return "Taper (CV)";
                case 5: return "Full / Term";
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
            string ursStr = urs == 2 ? "2 (Function / Sac)" : (urs == 1 ? "1 (Host / OTG)" : urs.ToString());

            Native.LGE_SMB5_STATUS st;
            int err;
            string info = "";
            if (!string.IsNullOrEmpty(banner)) info += ">> " + banner + "\r\n\r\n";
            info += "Windows Pin  : " + batPct + " | " + acStr + "\r\n";
            info += "URS RoleMode : " + ursStr + "\r\n";

            if (SwitchHelper.TryGetDriverStatus(out st, out err))
            {
                string drvMode = st.ActiveMode == 1 ? "SAC PIN (Charge)" : (st.ActiveMode == 2 ? "CONG CHUYEN (OTG 5V)" : "Passive");
                bool vbus = (st.UsbinRtSts & 0x10) != 0;
                bool otg = (st.OtgCmd & 0x01) != 0;
                info += "Driver SMB5  : DANG CHAY (" + drvMode + ")\r\n";
                info += "Trang thai   : " + ChgStage(st.ChgrStatus1) + " | VBUS=" + (vbus ? "CO" : "KHONG") + " | OTG 5V=" + (otg ? "BAT" : "TAT") + "\r\n";
                info += "Dong/Ap      : FCC=" + (st.FastChargeCfg * 50) + "mA | ICL=" + (st.IclStatus * 50) + "mA | FV=" + (3600 + st.FloatVoltageCfg * 10) + "mV\r\n";
                info += "Watchdog     : Tick #" + st.WatchdogTicks + (st.ThermalFaultPaused != 0 ? " [TAM DUNG DO NHIET/OV]" : " [OK]");
            }
            else
            {
                info += "Driver SMB5  : CHUA CHAY (Err=" + err + ")\r\n";
                info += "Goi y        : Chay Install-Charging-Driver.bat & Restart 1 lan.";
            }

            lblStatus.Text = info;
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
                if (a == "--charge") { SwitchHelper.SwitchToCharge(); return; }
                if (a == "--otg")    { SwitchHelper.SwitchToOtg(); return; }
                if (a == "--bright25") { SwitchHelper.ApplyBrightness(25); return; }
            }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
        }
    }
}
