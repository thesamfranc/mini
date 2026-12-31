import { PowerIcon } from "@phosphor-icons/react/Power";
import { useEffect, useRef, useState } from "react";

import { cx } from "@/cva.config";
import type { NetBirdStatus, VpnMode } from "@/utils/netbird";
import Card from "@components/Card";
import { ConfirmDialog } from "@components/ConfirmDialog";
import { TailscaleIcon } from "@components/Icons";
import { NetBirdIcon } from "@components/NetBirdIcon";
import { useJsonRpc } from "@hooks/useJsonRpc";
import { m } from "@localizations/messages.js";

export function useVpnStatus(supported: boolean) {
  const { request } = useJsonRpc();
  const [status, setStatus] = useState<NetBirdStatus | null>();
  useEffect(() => {
    setStatus(undefined);
    if (!supported) return;
    let cancelled = false;
    let timer: ReturnType<typeof setTimeout>;
    async function read() {
      const res = await request("getNetBirdStatus", {}, 4000);
      if (cancelled) return;
      const next = typeof res === "string" || "error" in res ? null : (res.result as NetBirdStatus);
      setStatus(next);
      timer = setTimeout(read, next?.manageable && next.busy ? 800 : 4000);
    }
    void read();
    return () => {
      cancelled = true;
      clearTimeout(timer);
    };
  }, [request, supported]);
  return supported ? status : undefined;
}

export function VpnSelector({ status }: { status?: NetBirdStatus | null }) {
  const { request } = useJsonRpc();
  const [target, setTarget] = useState<VpnMode>();
  const [saving, setSaving] = useState(false);
  const [refused, setRefused] = useState(false);
  const locked = useRef(false);
  const current = status?.manageable ? status.vpnMode : undefined;
  useEffect(() => {
    setTarget(undefined);
    setRefused(false);
    locked.current = false;
    setSaving(false);
  }, [current]);
  useEffect(() => {
    if (status?.manageable && status.failed) {
      locked.current = false;
      setSaving(false);
    }
  }, [status]);
  if (!status?.manageable || !current) return null;
  if (current === "unavailable") return <p role="alert">{m.remote_access_unavailable()}</p>;

  const choices = [
    { mode: "off", label: m.vpn_off(), Icon: PowerIcon },
    { mode: "netbird", label: "NetBird", Icon: NetBirdIcon },
    { mode: "tailscale", label: "Tailscale", Icon: TailscaleIcon },
  ] as const;
  const disabled = status.busy || saving;
  async function apply() {
    if (!target || disabled || locked.current) return;
    locked.current = true;
    setSaving(true);
    setTarget(undefined);
    setRefused(false);
    const res = await request("setVpnMode", { current, target }, 5000);
    if (typeof res !== "string" && !("error" in res) && res.result === true) return;
    setRefused(true);
    setSaving(false);
    locked.current = false;
  }
  return (
    <Card>
      <div className="space-y-3 p-4 text-sm text-ink">
        <h3 className="font-semibold">{m.vpn_mode()}</h3>
        <div
          role="group"
          aria-label={m.vpn_mode()}
          className="flex gap-1 rounded-lg bg-surface-strong p-1"
        >
          {choices.map(({ mode, label, Icon }) => (
            <button
              type="button"
              key={mode}
              aria-pressed={mode === current}
              disabled={disabled || mode === current}
              onClick={() => setTarget(mode)}
              className={cx(
                "flex min-h-11 flex-1 flex-col items-center justify-center gap-1 rounded-md px-1 py-2 text-[13px] font-medium focus-visible:outline-2 focus-visible:outline-accent sm:flex-row sm:gap-2",
                mode === current
                  ? "bg-accent text-white shadow-sm"
                  : "text-ink-muted enabled:cursor-pointer enabled:hover:bg-surface disabled:opacity-60",
              )}
            >
              <Icon className="size-4 shrink-0 fill-current!" />
              {label}
            </button>
          ))}
        </div>
        <p className="text-[13px] text-ink-muted">
          {disabled ? m.netbird_waiting() : m.vpn_hint()}
        </p>
        {(refused || status.failed) && (
          <p role="alert" className="text-amber-700 dark:text-amber-400">
            {m.netbird_failed()}
          </p>
        )}
      </div>
      {target && !disabled && (
        <ConfirmDialog
          open
          variant="warning"
          title={
            target === "off"
              ? m.vpn_turn_off()
              : m.vpn_switch({ provider: target === "netbird" ? "NetBird" : "Tailscale" })
          }
          description={
            <>
              {target === "off" ? m.vpn_stop_hint() : m.vpn_switch_hint()} {m.netbird_restart()}
            </>
          }
          confirmText={m.vpn_apply()}
          onClose={() => setTarget(undefined)}
          onConfirm={() => void apply()}
        />
      )}
    </Card>
  );
}
