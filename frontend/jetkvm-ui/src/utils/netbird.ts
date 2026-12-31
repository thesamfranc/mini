import { m } from "@localizations/messages.js";

export type VpnMode = "off" | "netbird" | "tailscale";

export type NetBirdStatus =
  | { manageable: false }
  | {
      manageable: true;
      vpnMode?: VpnMode | "unavailable";
      enabled: boolean;
      configured: boolean;
      state: "Connected" | "Connecting" | "Disconnected" | "Degraded" | "NeedsSetup" | "Error";
      managementURL: string;
      ip: string;
      busy: boolean;
      failed: boolean;
    };

export function netBirdSummary(value: NetBirdStatus) {
  if (!value.manageable) return { status: m.netbird_local() };
  const labels = {
    Connected: m.tailscale_connected(),
    Connecting: m.tailscale_connecting(),
    Disconnected: m.peer_connection_disconnected(),
    NeedsSetup: m.remote_access_set_up(),
    Degraded: m.netbird_degraded(),
    Error: m.netbird_error(),
  };
  return {
    setup: !value.configured,
    connected: !value.busy && value.state === "Connected",
    status: value.busy
      ? m.netbird_waiting()
      : !value.configured
        ? m.remote_access_set_up()
        : labels[value.state],
    detail: value.ip || value.managementURL,
  };
}
