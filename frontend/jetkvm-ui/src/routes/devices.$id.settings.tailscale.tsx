import { LuTriangleAlert } from "react-icons/lu";
import { Navigate, useNavigate } from "react-router";

import Card from "@components/Card";
import { SettingsPageHeader } from "@components/SettingsPageheader";
import TailscaleCard from "@components/TailscaleCard";
import { VpnSelector, useVpnStatus } from "@components/VpnSelector";
import { useCapability, useDeviceStore } from "@hooks/stores";
import { m } from "@localizations/messages.js";

// Only a device with Tailscale has this page; on any other the page sends its
// visitor to the general settings.
export default function SettingsTailscaleRoute() {
  const navigate = useNavigate();
  const tailscale = useCapability("tailscale");
  const hasNetBird = useCapability("netbird");
  const vpn = useVpnStatus(hasNetBird);
  const reported = useDeviceStore(state => state.capabilities !== null);
  if (reported && !tailscale && !hasNetBird) return <Navigate to="../general" replace />;
  return (
    <div className="space-y-4">
      <SettingsPageHeader
        onBack={() => navigate("../remote")}
        title={m.tailscale_title()}
        description={m.tailscale_page_description()}
      />
      <VpnSelector status={vpn} />
      {hasNetBird && !tailscale ? (
        <Card>
          <p className="p-4 text-sm text-ink-muted">
            {vpn?.manageable === false ? m.netbird_access() : m.netbird_tailscale_inactive()}
          </p>
        </Card>
      ) : (
        <Card>
          <div className="flex items-center gap-3 rounded p-4">
            <LuTriangleAlert className="h-5 w-5 flex-shrink-0 text-amber-600 dark:text-amber-400" />
            <p className="text-sm font-medium text-amber-800 dark:text-amber-200">
              {m.tailscale_experimental()}
            </p>
          </div>
        </Card>
      )}
      {tailscale && <TailscaleCard vpnSelector={!!(vpn?.manageable && vpn.vpnMode)} />}
    </div>
  );
}
