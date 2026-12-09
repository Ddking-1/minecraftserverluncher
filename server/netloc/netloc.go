// Package netloc answers one question for the rest of the backend: how close
// are two observed client addresses, and should a credential minted at one of
// them be honoured at the other?
//
// It is deliberately pure: no database, no HTTP, no clock. Every rule here is
// unit tested, and the caller decides what to do with the level.
package netloc

import (
	"net"
	"net/netip"
)

// Level says how much two observations of the same client have in common.
// The zero value is Different, so an uninitialised value never authorizes.
type Level int

const (
	// Different means the two addresses share nothing we can vouch for: a
	// different country and a different network block.
	Different Level = iota
	// SameCountry means the addresses are in different blocks of the same
	// country. This is what a player sees when their ISP moves them to
	// another pool on the same day, and it is also what a stolen credential
	// used from the same country would look like, so it is allowed but logged.
	SameCountry
	// SameRegion means the addresses differ but sit in the same /16 (IPv4) or
	// /48 (IPv6). Carriers hand out addresses from such blocks by the
	// thousands, so this is the ordinary "my IP changed after a reconnect"
	// case.
	SameRegion
	// SamePrefix means the same /24 (IPv4) or /64 (IPv6). Almost every
	// connection of one household or one phone lands here.
	SamePrefix
	// Exact means the same address.
	Exact
)

func (l Level) String() string {
	switch l {
	case Exact:
		return "exact"
	case SamePrefix:
		return "same_prefix"
	case SameRegion:
		return "same_region"
	case SameCountry:
		return "same_country"
	default:
		return "different"
	}
}

// AllowsJoin is the policy for a single-use join ticket: a ticket may be spent
// from the network it was issued to, or from a network close enough that an
// honest IP change explains it. Anything else is refused, and the launcher
// mints a new ticket from wherever the player actually is.
//
// SameCountry is allowed because a false refusal here is visible to the player
// as "the game will not start" and a false accept is bounded by the ticket's
// two-minute life, its single use and the presence lease.
func (l Level) AllowsJoin() bool {
	switch l {
	case Exact, SamePrefix, SameRegion, SameCountry:
		return true
	default:
		return false
	}
}

// Normalize returns a canonical address, or the zero Addr when ip is not a
// usable client address. Loopback, unspecified and multicast are rejected:
// they say nothing about where a player is, and treating "127.0.0.1" as a
// location would make every local client look identical.
func Normalize(ip net.IP) netip.Addr {
	if len(ip) == 0 {
		return netip.Addr{}
	}
	addr, ok := netip.AddrFromSlice(ip)
	if !ok {
		return netip.Addr{}
	}
	return normalizeAddr(addr)
}

// Parse accepts "1.2.3.4", "1.2.3.4:25565", "[::1]:25565" or a bare IPv6
// address, which is what proxy event APIs hand out in different places.
func Parse(s string) netip.Addr {
	if s == "" {
		return netip.Addr{}
	}
	if ap, err := netip.ParseAddrPort(s); err == nil {
		return normalizeAddr(ap.Addr())
	}
	addr, err := netip.ParseAddr(s)
	if err != nil {
		return netip.Addr{}
	}
	return normalizeAddr(addr)
}

func normalizeAddr(addr netip.Addr) netip.Addr {
	if !addr.IsValid() {
		return netip.Addr{}
	}
	// A v4 address embedded in a v6 address is still the same client; unmap
	// first so 81.2.69.142 and ::ffff:81.2.69.142 compare equal.
	addr = addr.Unmap().WithZone("")
	if addr.IsLoopback() || addr.IsUnspecified() || addr.IsMulticast() ||
		addr.IsLinkLocalUnicast() {
		return netip.Addr{}
	}
	return addr
}

// Prefix is the address label stored with a ticket: /24 for IPv4, /64 for
// IPv6. It is coarse on purpose. Storing the exact address would make the
// database a log of where every player lives, while the /24 is enough to
// recognise "the same connection".
func Prefix(addr netip.Addr) netip.Prefix {
	if !addr.IsValid() {
		return netip.Prefix{}
	}
	bits := 24
	if addr.Is6() {
		bits = 64
	}
	prefix, err := addr.Prefix(bits)
	if err != nil {
		return netip.Prefix{}
	}
	return prefix
}

// Region is the wider label used to tolerate an ISP reassigning an address to
// the same customer: /16 for IPv4, /48 for IPv6.
func Region(addr netip.Addr) netip.Prefix {
	if !addr.IsValid() {
		return netip.Prefix{}
	}
	bits := 16
	if addr.Is6() {
		bits = 48
	}
	prefix, err := addr.Prefix(bits)
	if err != nil {
		return netip.Prefix{}
	}
	return prefix
}

// PrefixString is the stable text stored in the database. An invalid address
// yields the empty string, never a value that could collide with a real
// network.
func PrefixString(addr netip.Addr) string {
	p := Prefix(addr)
	if !p.IsValid() {
		return ""
	}
	return p.String()
}

// ParsePrefix reads a stored network label ("81.2.69.0/24"). It never returns
// a host prefix: the stored value is always a network, and a caller that
// accidentally stores an address still compares against that single address.
func ParsePrefix(s string) netip.Prefix {
	prefix, err := netip.ParsePrefix(s)
	if err != nil {
		return netip.Prefix{}
	}
	return prefix.Masked()
}

// ComparePrefix ranks a presented address against the coarse network stored
// with a ticket. It is the counterpart of Compare for the case where only the
// prefix was kept: the exact address was deliberately not stored, so the
// strongest level it can prove is SamePrefix.
//
// An empty or unparseable stored network, or an invalid presented address,
// yields Different: no evidence must never read as "same network".
func ComparePrefix(stored netip.Prefix, presented netip.Addr, countryA, countryB string) Level {
	if !stored.IsValid() || !presented.IsValid() {
		return Different
	}
	if stored.Contains(presented) {
		return SamePrefix
	}
	// Same family only: a /48 of a v4 address is not a thing, and asking for
	// it would silently compare two unrelated networks.
	if stored.Addr().BitLen() == presented.BitLen() {
		bits := 16
		if presented.Is6() {
			bits = 48
		}
		if region, err := presented.Prefix(bits); err == nil {
			if storedRegion := netip.PrefixFrom(stored.Addr(), bits); storedRegion.IsValid() {
				if region.Masked() == storedRegion.Masked() {
					return SameRegion
				}
			}
		}
	}
	if countryA != "" && countryB != "" && countryA == countryB {
		return SameCountry
	}
	return Different
}

// Compare ranks two observations. countryA and countryB come from the optional
// geo database and may be empty; an empty country never matches, because
// "unknown" must not read as "same".
func Compare(a, b netip.Addr, countryA, countryB string) Level {
	if !a.IsValid() || !b.IsValid() {
		return Different
	}
	if a == b {
		return Exact
	}
	pa, pb := Prefix(a), Prefix(b)
	if pa.IsValid() && pa == pb {
		return SamePrefix
	}
	ra, rb := Region(a), Region(b)
	if ra.IsValid() && ra == rb {
		return SameRegion
	}
	if countryA != "" && countryB != "" && countryA == countryB {
		return SameCountry
	}
	return Different
}
