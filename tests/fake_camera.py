# Servidor RTSP de prueba: simula una cámara Hikvision con usuario/clave y pista de audio.
# Uso: python3 fake_camera.py <puerto> <h264|h265>
import sys, gi
gi.require_version('Gst', '1.0'); gi.require_version('GstRtspServer', '1.0')
from gi.repository import Gst, GstRtspServer, GLib
Gst.init(None)
port = sys.argv[1] if len(sys.argv) > 1 else "8554"
codec = sys.argv[2] if len(sys.argv) > 2 else "h264"
srv = GstRtspServer.RTSPServer(); srv.set_service(port)
f = GstRtspServer.RTSPMediaFactory()
def has(e): return Gst.ElementFactory.find(e) is not None
h264 = "x264enc tune=zerolatency speed-preset=ultrafast key-int-max=30" if has("x264enc") else "openh264enc complexity=low gop-size=30 ! h264parse"
enc = f"{h264} ! rtph264pay name=pay0 pt=96" if codec=="h264" else "x265enc tune=zerolatency speed-preset=ultrafast key-int-max=30 ! rtph265pay name=pay0 pt=96"
f.set_launch(f"( videotestsrc is-live=true pattern=ball ! video/x-raw,width=1920,height=1080,framerate=25/1 ! {enc} audiotestsrc is-live=true ! alawenc ! rtppcmapay name=pay1 pt=8 )")
f.set_shared(True)
auth = GstRtspServer.RTSPAuth()
token = GstRtspServer.RTSPToken(); token.set_string('media.factory.role', 'user')
basic = GstRtspServer.RTSPAuth.make_basic('admin', 'Cl@ve#1')
auth.add_basic(basic, token); srv.set_auth(auth)
perm = GstRtspServer.RTSPPermissions(); perm.add_role_from_structure(Gst.Structure.new_from_string('user, media.factory.access=(boolean)true, media.factory.construct=(boolean)true'))
f.set_permissions(perm)
srv.get_mount_points().add_factory("/Streaming/Channels/101", f)
srv.attach(None); print("listo", port, codec, flush=True)
GLib.MainLoop().run()
