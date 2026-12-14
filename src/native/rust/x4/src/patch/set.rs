//! A run of a module's sites installed, checked and restored together (5b's `x4_patch_set`). Only the order and
//! the policy are here; every site is installed, checked and restored by the C library's own calls (`Site`).
use super::site::Site;

/// What `Set::install` does when a site does not go in.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Policy {
    /// Take back, first to last, the sites this call put in; nothing of the set stays written.
    AllOrNone,
    /// Stop at the failing site; the sites before it stay installed (for a later restore).
    InOrder,
}

/// A run of sites in the module's state (a contiguous array, first to last) and how it is installed.
#[derive(Clone, Copy)]
pub struct Set<'a> {
    sites: &'a [Site],
    policy: Policy,
}

impl<'a> Set<'a> {
    /// All or none: a failed install leaves no site of the set written.
    pub const fn all_or_none(sites: &'a [Site]) -> Self {
        Self { sites, policy: Policy::AllOrNone }
    }

    /// In order: a failed install keeps what went in before it.
    pub const fn in_order(sites: &'a [Site]) -> Self {
        Self { sites, policy: Policy::InOrder }
    }

    /// Install every site, first to last; true when all went in. At the first failure: all-or-none takes back the
    /// ones this call installed (first to last; one someone changed meanwhile stays installed and shows in
    /// `owned`), in-order keeps them.
    pub fn install(&self) -> bool {
        for (failed, site) in self.sites.iter().enumerate() {
            if site.install() {
                continue;
            }
            if self.policy == Policy::AllOrNone {
                for installed in &self.sites[..failed] {
                    installed.restore();
                }
            }
            return false;
        }
        true
    }

    /// Every site is installed and holds ours; stops at the first that does not.
    pub fn owned(&self) -> bool {
        self.sites.iter().all(Site::owned)
    }

    /// `count` sites from `first` are installed and hold ours (a large set checked a part per tick); sites past
    /// the end of the set are not checked.
    pub fn owned_slice(&self, first: usize, count: usize) -> bool {
        self.sites.iter().skip(first).take(count).all(Site::owned)
    }

    /// Restore every installed site, first to last, going on past a failure; true when none is left patched. A
    /// site never installed is not touched.
    pub fn restore(&self) -> bool {
        let mut all = true;
        for site in self.sites {
            if site.installed() && !site.restore() {
                all = false;
            }
        }
        all
    }
}
