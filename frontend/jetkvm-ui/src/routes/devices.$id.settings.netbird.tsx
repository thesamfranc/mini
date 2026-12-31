import { useEffect, useRef, useState } from "react";
import { Navigate, useNavigate } from "react-router";

import { netBirdSummary, type NetBirdStatus } from "@/utils/netbird";
import { Button } from "@components/Button";
import Card from "@components/Card";
import { ConfirmDialog } from "@components/ConfirmDialog";
import { InputFieldWithLabel } from "@components/InputField";
import { NetBirdIcon } from "@components/NetBirdIcon";
import { SettingsPageHeader } from "@components/SettingsPageheader";
import { VpnSelector } from "@components/VpnSelector";
import { useCapability, useDeviceStore } from "@hooks/stores";
import { useJsonRpc } from "@hooks/useJsonRpc";
import { m } from "@localizations/messages.js";

type Change = "connect" | "disconnect" | "forget";

export default function SettingsNetBirdRoute() {
  const navigate = useNavigate();
  const supported = useCapability("netbird");
  const reported = useDeviceStore(state => state.capabilities !== null);
  const { request } = useJsonRpc();
  const [status, setStatus] = useState<NetBirdStatus>();
  const [confirm, setConfirm] = useState<Change>();
  const [url, setUrl] = useState("");
  const [key, setKey] = useState("");
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState(false);
  const [unavailable, setUnavailable] = useState(false);
  const generation = useRef(0);

  useEffect(() => {
    if (!supported || saving) return;
    const run = ++generation.current;
    let cancelled = false;
    let timer: ReturnType<typeof setTimeout>;
    async function read() {
      const res = await request("getNetBirdStatus", {}, 4000);
      if (cancelled || run !== generation.current) return;
      const next =
        typeof res === "string" || "error" in res ? undefined : (res.result as NetBirdStatus);
      setStatus(next);
      setUnavailable(!next);
      if (!next?.manageable || !next.enabled || next.configured) setKey("");
      if (!next?.manageable) {
        setConfirm(undefined);
        setUrl("");
      }
      timer = setTimeout(read, next?.manageable && next.busy ? 800 : 3000);
    }
    void read();
    return () => {
      cancelled = true;
      clearTimeout(timer);
    };
  }, [request, supported, saving]);

  async function change(action: Change | "join") {
    if (saving || !status?.manageable || status.busy) return;
    ++generation.current;
    setSaving(true);
    setError(false);
    setConfirm(undefined);
    const params =
      action === "join"
        ? { action, managementURL: url.trim().replace(/\/$/, ""), setupKey: key.trim() }
        : { action };
    setKey("");
    const response = await request("setNetBirdConfig", params);
    setError(typeof response === "string" || "error" in response || !response.result);
    setSaving(false);
  }

  if (reported && !supported) return <Navigate to="../general" replace />;
  const disabled = saving || Boolean(status?.manageable && status.busy);
  const labels = {
    connect: status?.manageable && status.configured ? m.netbird_connect() : m.netbird_select(),
    disconnect: m.netbird_disconnect(),
    forget: m.netbird_forget(),
  };
  const hints = {
    connect: m.netbird_select_hint(),
    disconnect: m.netbird_disconnect_hint(),
    forget: m.netbird_forget_hint(),
  };
  return (
    <div className="space-y-4">
      <SettingsPageHeader
        title="NetBird"
        description={m.netbird_description()}
        onBack={() => navigate("../remote")}
      />
      <VpnSelector status={saving ? undefined : status} />
      <Card>
        <div className="space-y-4 p-4 text-sm text-ink">
          <div className="flex items-center gap-2">
            <NetBirdIcon className="size-5" />
            <h3 className="font-semibold">{m.tailscale_status()}</h3>
            <span
              role="status"
              className={
                status?.manageable && status.state === "Connected"
                  ? "text-green-600 dark:text-green-400"
                  : "text-ink-muted"
              }
            >
              {saving
                ? m.netbird_waiting()
                : status
                  ? netBirdSummary(status).status
                  : unavailable
                    ? m.remote_access_unavailable()
                    : m.loading()}
            </span>
          </div>
          {status && !status.manageable && <p>{m.netbird_access()}</p>}
          {status?.manageable && (
            <>
              {status.managementURL && (
                <div className="space-y-1">
                  <div className="text-xs text-ink-subtle">{m.netbird_origin()}</div>
                  <div className="wrap-anywhere">{status.managementURL}</div>
                </div>
              )}
              {status.ip && (
                <div>
                  <span className="text-ink-subtle">{m.netbird_ip()} </span>
                  <span className="font-mono select-all">{status.ip}</span>
                </div>
              )}
              {status.state === "Error" && (
                <p className="text-amber-700 dark:text-amber-400">{m.netbird_retry()}</p>
              )}
              <p className="text-[13px] text-ink-subtle">{m.netbird_api()}</p>
              {status.enabled && !status.configured && (
                <div className="space-y-3">
                  <InputFieldWithLabel
                    size="SM"
                    id="netbird-url"
                    type="url"
                    label={m.netbird_origin()}
                    description={m.netbird_origin_hint()}
                    placeholder="https://netbird.example.com"
                    value={url}
                    onChange={e => setUrl(e.target.value)}
                    disabled={disabled}
                    maxLength={128}
                    autoComplete="off"
                  />
                  <InputFieldWithLabel
                    size="SM"
                    id="netbird-key"
                    type="password"
                    label={m.netbird_key()}
                    description={m.netbird_key_hint()}
                    value={key}
                    onChange={e => setKey(e.target.value)}
                    disabled={disabled}
                    maxLength={63}
                    autoComplete="off"
                  />
                  <Button
                    size="SM"
                    type="button"
                    theme="primary"
                    text={m.netbird_connect()}
                    onClick={() => void change("join")}
                    disabled={
                      disabled ||
                      !/^https:\/\/[a-z\d.-]+(?::\d+)?\/?$/i.test(url.trim()) ||
                      !/^[a-zA-Z0-9-]{16,63}$/.test(key.trim())
                    }
                  />
                </div>
              )}
              <div className="flex flex-wrap gap-2">
                {!status.vpnMode &&
                  (status.enabled ? (
                    <Button
                      size="SM"
                      theme="light"
                      text={labels.disconnect}
                      onClick={() => setConfirm("disconnect")}
                      disabled={disabled}
                    />
                  ) : (
                    <Button
                      size="SM"
                      theme="primary"
                      text={labels.connect}
                      onClick={() => setConfirm("connect")}
                      disabled={disabled}
                    />
                  ))}
                {status.enabled && status.configured && (
                  <Button
                    size="SM"
                    theme="light"
                    text={labels.forget}
                    onClick={() => setConfirm("forget")}
                    disabled={disabled}
                  />
                )}
              </div>
            </>
          )}
          {(error || (status?.manageable && !status.vpnMode && status.failed)) && (
            <p role="alert" className="text-amber-700 dark:text-amber-400">
              {m.netbird_failed()}
            </p>
          )}
        </div>
      </Card>
      {confirm && (
        <ConfirmDialog
          open
          variant={confirm === "forget" ? "danger" : "warning"}
          title={labels[confirm]}
          description={
            <>
              {hints[confirm]} {m.netbird_restart()}
            </>
          }
          confirmText={labels[confirm]}
          onClose={() => setConfirm(undefined)}
          onConfirm={() => void change(confirm)}
        />
      )}
    </div>
  );
}
