//! The docked menu's Get Up click records the seated player's key for replay on every client.
//! The UI guard owns the export and calls us while pilot_foot holds the claim.
mod c_api;
mod claim_arm;
mod clicks_resolve;
