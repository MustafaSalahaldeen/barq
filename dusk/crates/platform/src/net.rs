//! Fetching over https, open connections, adapters. All of it blocks: on a thread of its own.
use crate::util::*;
use windows::Win32::Foundation::*;
use windows::Win32::NetworkManagement::IpHelper::*;
use windows::Win32::NetworkManagement::Ndis::*;
use windows::Win32::Networking::WinHttp::*;
use windows::Win32::Networking::WinSock::*;
use windows::core::*;

struct Net(*mut std::ffi::c_void);
impl Drop for Net {
    fn drop(&mut self) {
        // SAFETY: opened by us; null is refused before.
        unsafe {
            let _ = WinHttpCloseHandle(self.0);
        }
    }
}
/// Only https, only 4 MB, only with the certificates Windows trusts.
pub fn get(url: &str) -> Option<String> {
    let (host, path) = url.strip_prefix("https://")?.split_once('/')?;
    let some = |p: *mut std::ffi::c_void| (!p.is_null()).then_some(Net(p));
    // SAFETY: handles are closed by their guards, in the right order; the buffer knows its length.
    unsafe {
        let s = some(WinHttpOpen(
            w!("Dusk"),
            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            None,
            None,
            0,
        ))?;
        WinHttpSetTimeouts(s.0, 8000, 8000, 8000, 15000).ok()?;
        let c = some(WinHttpConnect(s.0, &hs(host), 443, 0))?;
        let r = some(WinHttpOpenRequest(
            c.0,
            w!("GET"),
            &hs(&format!("/{path}")),
            None,
            None,
            std::ptr::null(),
            WINHTTP_FLAG_SECURE,
        ))?;
        WinHttpSendRequest(r.0, None, None, 0, 0, 0).ok()?;
        WinHttpReceiveResponse(r.0, std::ptr::null_mut()).ok()?;
        let (mut code, mut len) = (0u32, 4u32);
        WinHttpQueryHeaders(
            r.0,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            None,
            Some(&mut code as *mut _ as _),
            &mut len,
            std::ptr::null_mut(),
        )
        .ok()?;
        if code != 200 {
            return None;
        }
        let mut out = vec![];
        loop {
            let mut b = [0u8; 16384];
            let mut n = 0;
            WinHttpReadData(r.0, b.as_mut_ptr() as _, b.len() as u32, &mut n).ok()?;
            if n == 0 {
                return String::from_utf8(out).ok();
            }
            out.extend_from_slice(&b[..n as usize]);
            if out.len() > 4 << 20 {
                return None;
            }
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Conn {
    pub pid: u32,
    pub udp: bool,
    pub local: String,
    pub remote: String,
    pub state: &'static str,
}
pub fn connections() -> Vec<Conn> {
    use std::net::{IpAddr, Ipv4Addr, Ipv6Addr, SocketAddr};
    let port = |p: u32| u16::from_be(p as u16);
    let v4 = |a: u32, p: u32| {
        SocketAddr::new(IpAddr::V4(Ipv4Addr::from(u32::from_be(a))), port(p)).to_string()
    };
    let v6 =
        |a: [u8; 16], p: u32| SocketAddr::new(IpAddr::V6(Ipv6Addr::from(a)), port(p)).to_string();
    let mut out = vec![];
    let fetch = |f: &dyn Fn(*mut std::ffi::c_void, *mut u32) -> u32| {
        let mut len = 0;
        f(std::ptr::null_mut(), &mut len);
        for _ in 0..3 {
            let mut b = vec![0u32; len as usize / 4 + 1024];
            len = b.len() as u32 * 4;
            if f(b.as_mut_ptr() as _, &mut len) == 0 {
                return b;
            }
        }
        vec![0]
    };
    // SAFETY: each table begins with the number of its rows, and the rows follow.
    unsafe {
        let b = fetch(&|p, l| {
            GetExtendedTcpTable(
                Some(p),
                &mut *l,
                false,
                AF_INET.0 as u32,
                TCP_TABLE_OWNER_PID_ALL,
                0,
            )
        });
        for r in rows::<MIB_TCPROW_OWNER_PID>(&b) {
            out.push(Conn {
                pid: r.dwOwningPid,
                udp: false,
                local: v4(r.dwLocalAddr, r.dwLocalPort),
                remote: v4(r.dwRemoteAddr, r.dwRemotePort),
                state: state(r.dwState),
            });
        }
        let b = fetch(&|p, l| {
            GetExtendedTcpTable(
                Some(p),
                &mut *l,
                false,
                AF_INET6.0 as u32,
                TCP_TABLE_OWNER_PID_ALL,
                0,
            )
        });
        for r in rows::<MIB_TCP6ROW_OWNER_PID>(&b) {
            out.push(Conn {
                pid: r.dwOwningPid,
                udp: false,
                local: v6(r.ucLocalAddr, r.dwLocalPort),
                remote: v6(r.ucRemoteAddr, r.dwRemotePort),
                state: state(r.dwState),
            });
        }
        let b = fetch(&|p, l| {
            GetExtendedUdpTable(
                Some(p),
                &mut *l,
                false,
                AF_INET.0 as u32,
                UDP_TABLE_OWNER_PID,
                0,
            )
        });
        for r in rows::<MIB_UDPROW_OWNER_PID>(&b) {
            out.push(Conn {
                pid: r.dwOwningPid,
                udp: true,
                local: v4(r.dwLocalAddr, r.dwLocalPort),
                remote: "—".into(),
                state: "Open",
            });
        }
    }
    out
}
unsafe fn rows<T: Copy>(b: &[u32]) -> Vec<T> {
    let room = (b.len() * 4 - 4) / size_of::<T>();
    let n = (b[0] as usize).min(room);
    // SAFETY: every row is made of numbers of 32 bits, and n is no more than fits.
    unsafe {
        (0..n)
            .map(|i| (b.as_ptr().add(1) as *const T).add(i).read_unaligned())
            .collect()
    }
}
fn state(s: u32) -> &'static str {
    [
        "—",
        "Closed",
        "Listening",
        "Connecting",
        "Connecting",
        "Connected",
        "Closing",
        "Closing",
        "Waiting",
        "Closing",
        "Closing",
        "Waiting",
        "Closed",
    ]
    .get(s as usize)
    .copied()
    .unwrap_or("—")
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Adapter {
    pub name: String,
    pub device: String,
    pub wireless: bool,
    pub bits: u64,
}
/// The one that has a way to the internet.
pub fn adapter() -> Option<Adapter> {
    // SAFETY: the list is made of records that point to each other inside the buffer, which outlives the walk.
    unsafe {
        let mut len = 32768u32;
        let mut b = vec![0u64; len as usize / 8];
        let f = GET_ADAPTERS_ADDRESSES_FLAGS(
            GAA_FLAG_INCLUDE_GATEWAYS.0 | GAA_FLAG_SKIP_MULTICAST.0 | GAA_FLAG_SKIP_ANYCAST.0,
        );
        let mut r = GetAdaptersAddresses(
            AF_UNSPEC.0 as u32,
            f,
            None,
            Some(b.as_mut_ptr() as _),
            &mut len,
        );
        if r == ERROR_BUFFER_OVERFLOW.0 {
            b = vec![0u64; len as usize / 8 + 1];
            r = GetAdaptersAddresses(
                AF_UNSPEC.0 as u32,
                f,
                None,
                Some(b.as_mut_ptr() as _),
                &mut len,
            );
        }
        if r != 0 {
            return None;
        }
        let mut p = b.as_ptr() as *const IP_ADAPTER_ADDRESSES_LH;
        while let Some(a) = p.as_ref() {
            if a.OperStatus == IfOperStatusUp
                && a.IfType != IF_TYPE_SOFTWARE_LOOPBACK
                && !a.FirstGatewayAddress.is_null()
            {
                return Some(Adapter {
                    name: a.FriendlyName.to_string().unwrap_or_default(),
                    device: a.Description.to_string().unwrap_or_default(),
                    wireless: a.IfType == IF_TYPE_IEEE80211,
                    bits: a.TransmitLinkSpeed,
                });
            }
            p = a.Next;
        }
        None
    }
}
