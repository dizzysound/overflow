package airplay

import (
	"net"
	"testing"

	"github.com/grandcat/zeroconf"
)

func TestIsAirPlayMDNSInterface(t *testing.T) {
	tests := []struct {
		name    string
		iface   net.Interface
		hasIPv4 bool
		hasIPv6 bool
		want    bool
	}{
		{
			name:    "ethernet with usable ipv4",
			iface:   testInterface("enp0s31f6", net.FlagUp|net.FlagBroadcast|net.FlagMulticast),
			hasIPv4: true,
			want:    true,
		},
		{
			name:    "wifi with usable ipv6",
			iface:   testInterface("wlan0", net.FlagUp|net.FlagBroadcast|net.FlagMulticast),
			hasIPv6: true,
			want:    true,
		},
		{
			name:    "down interface",
			iface:   testInterface("eth0", net.FlagBroadcast|net.FlagMulticast),
			hasIPv4: true,
			want:    false,
		},
		{
			name:    "loopback interface",
			iface:   testInterface("lo", net.FlagUp|net.FlagLoopback|net.FlagMulticast),
			hasIPv4: true,
			want:    false,
		},
		{
			name:    "point to point tunnel",
			iface:   testInterface("ppp0", net.FlagUp|net.FlagPointToPoint|net.FlagMulticast),
			hasIPv4: true,
			want:    false,
		},
		{
			name:    "bluetooth pan interface",
			iface:   testInterface("bnep0", net.FlagUp|net.FlagBroadcast|net.FlagMulticast),
			hasIPv4: true,
			want:    false,
		},
		{
			name:    "bluetooth interface",
			iface:   testInterface("bt0", net.FlagUp|net.FlagBroadcast|net.FlagMulticast),
			hasIPv4: true,
			want:    false,
		},
		{
			name:    "docker bridge interface",
			iface:   testInterface("docker0", net.FlagUp|net.FlagBroadcast|net.FlagMulticast),
			hasIPv4: true,
			want:    false,
		},
		{
			name:  "no usable addresses",
			iface: testInterface("eth0", net.FlagUp|net.FlagBroadcast|net.FlagMulticast),
			want:  false,
		},
		{
			name:    "no multicast support",
			iface:   testInterface("eth0", net.FlagUp|net.FlagBroadcast),
			hasIPv4: true,
			want:    false,
		},
	}

	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			if got := isAirPlayMDNSInterface(tt.iface, tt.hasIPv4, tt.hasIPv6); got != tt.want {
				t.Fatalf("isAirPlayMDNSInterface() = %v, want %v", got, tt.want)
			}
		})
	}
}

func TestMDNSAddressFamilies(t *testing.T) {
	tests := []struct {
		name     string
		addrs    []net.Addr
		wantIPv4 bool
		wantIPv6 bool
	}{
		{
			name:     "private ipv4 is usable",
			addrs:    []net.Addr{testIPNet("192.168.1.25")},
			wantIPv4: true,
		},
		{
			name:     "unique local ipv6 is usable",
			addrs:    []net.Addr{testIPNet("fd00::25")},
			wantIPv6: true,
		},
		{
			name:     "ipv4 link local is usable, ipv6 link local is ignored",
			addrs:    []net.Addr{testIPNet("169.254.1.2"), testIPNet("fe80::1")},
			wantIPv4: true,
		},
		{
			name:  "loopback and unspecified addresses are ignored",
			addrs: []net.Addr{testIPNet("127.0.0.1"), testIPNet("::"), testIPNet("0.0.0.0")},
		},
		{
			name:     "mixed addresses keep usable families",
			addrs:    []net.Addr{testIPNet("fe80::1"), testIPNet("10.0.0.5"), testIPNet("fd12::5")},
			wantIPv4: true,
			wantIPv6: true,
		},
	}

	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			gotIPv4, gotIPv6 := mdnsAddressFamilies(tt.addrs)
			if gotIPv4 != tt.wantIPv4 || gotIPv6 != tt.wantIPv6 {
				t.Fatalf("mdnsAddressFamilies() = (%v, %v), want (%v, %v)", gotIPv4, gotIPv6, tt.wantIPv4, tt.wantIPv6)
			}
		})
	}
}

func TestMDNSTrafficMatchesEligibleInterfaceAddressFamilies(t *testing.T) {
	ifaces := []struct {
		iface   net.Interface
		hasIPv4 bool
		hasIPv6 bool
	}{
		{iface: testInterface("eth0", net.FlagUp|net.FlagBroadcast|net.FlagMulticast), hasIPv4: true},
		{iface: testInterface("wlan0", net.FlagUp|net.FlagBroadcast|net.FlagMulticast), hasIPv6: true},
		{iface: testInterface("bnep0", net.FlagUp|net.FlagBroadcast|net.FlagMulticast), hasIPv4: true},
	}

	var traffic zeroconf.IPType
	for _, candidate := range ifaces {
		if !isAirPlayMDNSInterface(candidate.iface, candidate.hasIPv4, candidate.hasIPv6) {
			continue
		}
		if candidate.hasIPv4 {
			traffic |= zeroconf.IPv4
		}
		if candidate.hasIPv6 {
			traffic |= zeroconf.IPv6
		}
	}

	if traffic != zeroconf.IPv4AndIPv6 {
		t.Fatalf("traffic = %v, want %v", traffic, zeroconf.IPv4AndIPv6)
	}
}

func TestUnescapeDNSName(t *testing.T) {
	tests := []struct {
		name string
		in   string
		want string
	}{
		{
			name: "escaped punctuation",
			in:   "Living\\ Room\\ \\(2\\)",
			want: "Living Room (2)",
		},
		{
			name: "utf8 apostrophe encoded as decimal bytes",
			in:   "Emily\\226\\128\\153s MacBook Pro",
			want: "Emily’s MacBook Pro",
		},
		{
			name: "simple ascii apostrophe remains literal",
			in:   "Emily\\'s MacBook Pro",
			want: "Emily's MacBook Pro",
		},
	}

	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			if got := unescapeDNSName(tt.in); got != tt.want {
				t.Fatalf("unescapeDNSName(%q) = %q, want %q", tt.in, got, tt.want)
			}
		})
	}
}

func TestParseFeaturesUsesLowThenHighWireOrder(t *testing.T) {
	if got, want := parseFeatures("0x89ABCDEF,0x01234567"), uint64(0x0123456789abcdef); got != want {
		t.Fatalf("parseFeatures() = 0x%x, want 0x%x", got, want)
	}
	if got, want := parseFeatures("0x1e5a7ffff7"), uint64(0x1e5a7ffff7); got != want {
		t.Fatalf("single-word parseFeatures() = 0x%x, want 0x%x", got, want)
	}
	if got := parseFeatures("not-a-feature-mask"); got != 0 {
		t.Fatalf("invalid parseFeatures() = 0x%x, want 0", got)
	}
}

// TestParseTXTLowercasesKeysCaseInsensitively covers RFC 6763 section 6.4:
// DNS-SD TXT keys are case-insensitive. An Android TV AirPlay receiver seen
// on-site advertised "deviceId" (capital I) and "Model", which populateDeviceFromTXT
// previously missed because it looked up "deviceid"/"model" case-sensitively.
func TestParseTXTLowercasesKeysCaseInsensitively(t *testing.T) {
	dev := &AirPlayDevice{}
	populateDeviceFromTXT(dev, parseTXT([]string{
		"deviceId=02:52:16:0A:AE:57",
		"Model=AppleTV3,2",
	}))
	if dev.DeviceID != "02:52:16:0A:AE:57" {
		t.Fatalf("DeviceID = %q, want %q", dev.DeviceID, "02:52:16:0A:AE:57")
	}
	if dev.Model != "AppleTV3,2" {
		t.Fatalf("Model = %q, want %q", dev.Model, "AppleTV3,2")
	}
}

func TestParseTXTPreservesValueCase(t *testing.T) {
	txt := parseTXT([]string{"DeviceID=02:52:16:0A:AE:57"})
	if got, want := txt["deviceid"], "02:52:16:0A:AE:57"; got != want {
		t.Fatalf("value case was altered: got %q, want %q", got, want)
	}
}

func TestParseServiceEntryPreservesCapabilityAdvertisement(t *testing.T) {
	entry := zeroconf.NewServiceEntry("Living\\ Room\\ TV", "_airplay._tcp", "local.")
	entry.Port = 7000
	entry.AddrIPv4 = []net.IP{net.ParseIP("192.168.1.124")}
	entry.Text = []string{
		"deviceid=46:7F:F0:39:E3:D8",
		"fex=1d9/St5/Fzw4oY7cDg",
		"features=0x4A7FDFD5,0x3C177FDE",
		"flags=0x18644",
		"model=AppleTV14,1",
		"protovers=1.1",
		"pi=92a5af57-631f-4453-8eb2-d90aa0558dea",
		"psi=447FF039-E3D8-4828-A804-3A60F64DBFCA",
		"pk=9d6c6f7b96fd15faad5b840fca30d2399daae390a7855ce7cd85fff2c604af0e",
		"srcvers=980.77.2",
		"osvers=27.0",
		"vv=1",
	}

	device := parseServiceEntry(entry)
	if device == nil {
		t.Fatal("parseServiceEntry returned nil")
	}
	if device.Name != "Living Room TV" || device.IP != "192.168.1.124" || device.Port != 7000 {
		t.Fatalf("address fields = %+v", device)
	}
	if device.Model != "AppleTV14,1" || device.DeviceID != "46:7F:F0:39:E3:D8" {
		t.Fatalf("identity fields = %+v", device)
	}
	if device.SourceVersion != "980.77.2" || device.ProtocolVersion != "1.1" || device.VV != 1 {
		t.Fatalf("version fields = %+v", device)
	}
	if device.PI != "92a5af57-631f-4453-8eb2-d90aa0558dea" || device.PSI != "447FF039-E3D8-4828-A804-3A60F64DBFCA" {
		t.Fatalf("pairing identifiers = %+v", device)
	}
	if device.Features != 0x3c177fde4a7fdfd5 || device.Flags != 0x18644 {
		t.Fatalf("legacy features/status = (0x%x, 0x%x)", device.Features, device.Flags)
	}
	if device.FEX != "1d9/St5/Fzw4oY7cDg" || device.FeaturesEx.Low64() != device.Features {
		t.Fatalf("extended features = %q/%x", device.FEX, []byte(device.FeaturesEx))
	}
	if !device.HasFeature(99) {
		t.Fatal("extended feature bit 99 was not preserved")
	}
	if device.RawTXT["osvers"] != "27.0" || device.RawTXT["fex"] != device.FEX {
		t.Fatalf("raw TXT = %#v", device.RawTXT)
	}
}

func TestFeatureSetSupportsBitsBeyondLegacyMask(t *testing.T) {
	features, err := decodeFeatureSet("AAAAAAAAAAAI") // bit 67 in little-endian wire order
	if err != nil {
		t.Fatal(err)
	}
	if features.Has(66) || !features.Has(67) {
		t.Fatalf("decoded feature bits = %x", []byte(features))
	}
}

func testInterface(name string, flags net.Flags) net.Interface {
	return net.Interface{Name: name, Flags: flags}
}

func testIPNet(ip string) *net.IPNet {
	parsed := net.ParseIP(ip)
	if parsed == nil {
		panic("invalid test IP: " + ip)
	}
	bits := 128
	if parsed.To4() != nil {
		bits = 32
	}
	return &net.IPNet{
		IP:   parsed,
		Mask: net.CIDRMask(bits, bits),
	}
}

func TestSupportsFairPlaySAP(t *testing.T) {
	rokuFeatures := uint64(0x38bcf46007f8ad0)
	if (&ReceiverInfo{Features: rokuFeatures}).SupportsFairPlaySAP() {
		t.Fatalf("Roku feature mask unexpectedly advertises FPSAP")
	}
	if (&AirPlayDevice{Features: rokuFeatures}).SupportsFairPlaySAP() {
		t.Fatalf("Roku discovery feature mask unexpectedly advertises FPSAP")
	}

	withFairPlay := rokuFeatures | FeatureFPSAP25
	if !(&ReceiverInfo{Features: withFairPlay}).SupportsFairPlaySAP() {
		t.Fatalf("ReceiverInfo with FPSAP bit did not advertise FairPlay SAP")
	}
	if !(&AirPlayDevice{Features: withFairPlay}).SupportsFairPlaySAP() {
		t.Fatalf("AirPlayDevice with FPSAP bit did not advertise FairPlay SAP")
	}
}

func TestSupportsScreenUsesMirroringFeatureNotRotation(t *testing.T) {
	if !(&AirPlayDevice{Features: FeatureScreen}).SupportsScreen() {
		t.Fatal("screen-mirroring feature was not recognized")
	}
	if (&AirPlayDevice{Features: FeatureScreenRotate}).SupportsScreen() {
		t.Fatal("screen-rotation-only feature was mistaken for screen mirroring")
	}
}

func TestSupportsTransientPairingUsesModernFeatureBits(t *testing.T) {
	for _, bit := range []uint64{FeatureSystemPairing, FeatureTransientPairing} {
		if !(&ReceiverInfo{Features: bit}).SupportsTransientPairing() {
			t.Fatalf("ReceiverInfo feature bit 0x%x did not advertise transient pairing", bit)
		}
		if !(&AirPlayDevice{Features: bit}).SupportsTransientPairing() {
			t.Fatalf("AirPlayDevice feature bit 0x%x did not advertise transient pairing", bit)
		}
	}

	// Bit 19 was previously (and incorrectly) treated as transient pairing.
	if (&ReceiverInfo{Features: 1 << 19}).SupportsTransientPairing() {
		t.Fatal("legacy bit 19 unexpectedly advertises transient pairing")
	}
	if (*ReceiverInfo)(nil).SupportsTransientPairing() {
		t.Fatal("nil ReceiverInfo advertises transient pairing")
	}
}

func TestModernPairingClassificationRejectsThirdPartyFeatureMasks(t *testing.T) {
	const rokuFeatures = uint64(0x38bcf46007f8ad0)

	tests := []struct {
		name     string
		features uint64
		want     bool
	}{
		{name: "system pairing", features: FeatureSystemPairing, want: true},
		{name: "transient pairing", features: FeatureTransientPairing, want: true},
		{name: "CoreUtils pairing", features: 1 << 38, want: true},
		{name: "HomeKit access control", features: 1 << 46, want: true},
		{name: "legacy pairing", features: 1 << 27},
		{name: "Roku", features: rokuFeatures},
		{name: "third-party bit 26 with modern bits", features: 1<<26 | FeatureSystemPairing | FeatureTransientPairing},
		{name: "third-party bit 51 with modern bits", features: 1<<51 | FeatureSystemPairing | FeatureTransientPairing},
	}

	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			if got := (&ReceiverInfo{Features: tt.features}).usesModernPairing(); got != tt.want {
				t.Fatalf("usesModernPairing() = %v, want %v", got, tt.want)
			}
		})
	}

	if (*ReceiverInfo)(nil).usesModernPairing() {
		t.Fatal("nil ReceiverInfo uses modern pairing")
	}
}

// TestParseServiceEntryKeepsAllAdvertisedIPv4Addresses is the field-report
// regression: the Newline/UxPlay panel advertises both its Ethernet address
// on a venue camera network (the sender's own subnet) and a second,
// unreachable address from another interface. Discovery must keep both in
// IPs and dial the same-subnet one, not just entry.AddrIPv4[0].
func TestParseServiceEntryKeepsAllAdvertisedIPv4Addresses(t *testing.T) {
	origIfaces, origAddrs := netInterfaces, netInterfaceAddrs
	defer func() {
		netInterfaces, netInterfaceAddrs = origIfaces, origAddrs
		resetLocalAddrCacheForTest()
	}()
	fakeAttachedNetwork(t, "10.20.0.5/24")
	resetLocalAddrCacheForTest()

	entry := zeroconf.NewServiceEntry("Gallery", "_airplay._tcp", "local.")
	entry.Port = 7000
	entry.AddrIPv4 = []net.IP{net.ParseIP("192.168.1.168"), net.ParseIP("10.20.0.164")}

	device := parseServiceEntry(entry)
	if device == nil {
		t.Fatal("parseServiceEntry returned nil")
	}
	if len(device.IPs) != 2 || !device.IPs[0].Equal(net.ParseIP("192.168.1.168")) || !device.IPs[1].Equal(net.ParseIP("10.20.0.164")) {
		t.Fatalf("IPs = %v, want both advertised addresses preserved in order", device.IPs)
	}
	if device.IP != "10.20.0.164" {
		t.Fatalf("IP = %q, want the same-subnet address 10.20.0.164", device.IP)
	}
}

// fakeAttachedNetwork overrides netInterfaces/netInterfaceAddrs so
// localIPv4Networks() reports a single Up, non-loopback interface holding
// cidr (e.g. "10.20.0.5/24"), without depending on the real host's network
// configuration. Callers restore the originals themselves.
func fakeAttachedNetwork(t *testing.T, cidr string) {
	t.Helper()
	ip, ipNet, err := net.ParseCIDR(cidr)
	if err != nil {
		t.Fatalf("ParseCIDR(%q): %v", cidr, err)
	}
	fakeIface := net.Interface{Name: "fake0", Flags: net.FlagUp}
	netInterfaces = func() ([]net.Interface, error) {
		return []net.Interface{fakeIface}, nil
	}
	netInterfaceAddrs = func(iface net.Interface) ([]net.Addr, error) {
		if iface.Name != fakeIface.Name {
			return nil, nil
		}
		return []net.Addr{&net.IPNet{IP: ip, Mask: ipNet.Mask}}, nil
	}
}

func TestParseServiceEntryRejectsUnsafeIPsAndPorts(t *testing.T) {
	for _, tc := range []struct {
		name string
		v4   []net.IP
		v6   []net.IP
		port int
		want string
	}{
		{name: "loopback v4", v4: []net.IP{net.ParseIP("127.0.0.1")}, port: 7000},
		{name: "loopback v6", v6: []net.IP{net.ParseIP("::1")}, port: 7000},
		{name: "ipv4-mapped loopback", v6: []net.IP{net.ParseIP("::ffff:127.0.0.1")}, port: 7000},
		{name: "link-local v6 unzoned", v6: []net.IP{net.ParseIP("fe80::1")}, port: 7000},
		{name: "link-local v4 kept", v4: []net.IP{net.ParseIP("169.254.10.5")}, port: 7000, want: "169.254.10.5"},
		{name: "unspecified", v4: []net.IP{net.IPv4zero}, port: 7000},
		{name: "multicast", v4: []net.IP{net.ParseIP("224.0.0.251")}, port: 7000},
		{name: "zero port", v4: []net.IP{net.ParseIP("192.168.1.50")}, port: 0},
		{name: "port too high", v4: []net.IP{net.ParseIP("192.168.1.50")}, port: 65536},
		{
			name: "filters unsafe and keeps safe",
			v4:   []net.IP{net.ParseIP("127.0.0.1"), net.ParseIP("192.168.1.50")},
			port: 7000,
			want: "192.168.1.50",
		},
	} {
		t.Run(tc.name, func(t *testing.T) {
			entry := zeroconf.NewServiceEntry("Test", "_airplay._tcp", "local.")
			entry.Port = tc.port
			entry.AddrIPv4 = tc.v4
			entry.AddrIPv6 = tc.v6
			dev := parseServiceEntry(entry)
			if tc.want == "" {
				if dev != nil {
					t.Fatalf("parseServiceEntry returned %+v, want nil", dev)
				}
				return
			}
			if dev == nil || dev.IP != tc.want {
				t.Fatalf("parseServiceEntry = %+v, want IP %q", dev, tc.want)
			}
		})
	}
}
