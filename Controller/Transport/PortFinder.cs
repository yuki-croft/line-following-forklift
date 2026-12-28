using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO.Ports;
using System.Management;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using Microsoft.Win32;

namespace ForkliftPc
{
    sealed class PortChoice
    {
        public string Target;      // "COM5" 또는 "tcp:5555"
        public string Label;
        public bool Recommended;
        public override string ToString() { return Label; }
    }

    /// <summary>COM 포트 목록. 블루투스 포트는 '보내는 포트'(지게차 주소가 들어 있음)와 '받는 포트'를 구별한다.</summary>
    static class PortFinder
    {
        static readonly Regex ComName = new Regex(@"\((COM[0-9]+)\)");
        static readonly Regex BtAddress = new Regex(@"&([0-9A-F]{12})_", RegexOptions.IgnoreCase);

        public static List<PortChoice> Find()
        {
            Dictionary<string, string> names = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            Dictionary<string, string> devices = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                using (ManagementObjectSearcher search = new ManagementObjectSearcher(
                    "SELECT Name, PNPDeviceID FROM Win32_PnPEntity WHERE Name LIKE '%(COM%'"))
                {
                    foreach (ManagementBaseObject item in search.Get())
                    {
                        string name = Convert.ToString(item["Name"]);
                        string device = Convert.ToString(item["PNPDeviceID"]);
                        Match match = ComName.Match(name);
                        if (!match.Success) continue;
                        names[match.Groups[1].Value] = name;
                        devices[match.Groups[1].Value] = device;
                    }
                }
            }
            catch (Exception) { }

            List<PortChoice> result = new List<PortChoice>();
            foreach (string port in SerialPort.GetPortNames())
            {
                if (result.Exists(delegate (PortChoice p) { return p.Target.Equals(port, StringComparison.OrdinalIgnoreCase); })) continue;
                string name, device;
                names.TryGetValue(port, out name);
                devices.TryGetValue(port, out device);
                PortChoice choice = new PortChoice();
                choice.Target = port;
                if (device != null && device.StartsWith("BTHENUM", StringComparison.OrdinalIgnoreCase))
                {
                    Match address = BtAddress.Match(device);
                    string mac = address.Success ? address.Groups[1].Value : "";
                    if (mac.Length == 0 || mac.Trim('0').Length == 0)
                    {
                        choice.Label = port + " · 블루투스 받는 포트 (쓰지 않음)";
                    }
                    else
                    {
                        string deviceName = BluetoothName(mac);
                        choice.Label = port + " · 블루투스 보내는 포트" + (deviceName.Length > 0 ? " · " + deviceName : " · " + mac);
                        choice.Recommended = true;
                    }
                }
                else
                {
                    choice.Label = port + (name != null ? " · " + name : "");
                }
                result.Add(choice);
            }
            result.Sort(delegate (PortChoice a, PortChoice b)
            {
                if (a.Recommended != b.Recommended) return a.Recommended ? -1 : 1;
                return PortNumber(a.Target).CompareTo(PortNumber(b.Target));
            });
            return result;
        }

        static int PortNumber(string port)
        {
            int number;
            return int.TryParse(port.Substring(3), out number) ? number : 9999;
        }

        static string BluetoothName(string mac)
        {
            try
            {
                using (RegistryKey key = Registry.LocalMachine.OpenSubKey(
                    @"SYSTEM\CurrentControlSet\Services\BTHPORT\Parameters\Devices\" + mac.ToLowerInvariant()))
                {
                    if (key == null) return "";
                    byte[] raw = key.GetValue("Name") as byte[];
                    if (raw == null) return "";
                    int length = Array.IndexOf(raw, (byte)0);
                    if (length < 0) length = raw.Length;
                    return Encoding.UTF8.GetString(raw, 0, length).Trim();
                }
            }
            catch (Exception) { return ""; }
        }
    }
}
