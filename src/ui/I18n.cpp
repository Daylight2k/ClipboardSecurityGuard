#include "ui/I18n.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>

#include <atomic>
#include <string_view>
#include <unordered_map>

namespace csg::ui {

namespace {

std::atomic<int> g_lang{static_cast<int>(AppLanguage::English)};

struct Entry {
    const char* en;
    const char* vi;
    const char* ko;
};

const std::unordered_map<std::string_view, Entry>& table() {
    static const std::unordered_map<std::string_view, Entry> kTable = {
        // App & Common
        {"app.name", {"Clipboard Security Guard", "Clipboard Security Guard", "Clipboard Security Guard"}},
        {"app.already_running", {
            "Clipboard Security Guard is already running in the system tray.",
            "Clipboard Security Guard đang chạy sẵn ở khay hệ thống (System Tray).",
            "Clipboard Security Guard가 이미 시스템 트레이에서 실행 중입니다."}},

        // Status
        {"status.monitoring", {"MONITORING", "ĐANG BẢO VỆ", "모니터링 중"}},
        {"status.paused", {"PAUSED", "TẠM DỪNG", "일시 중지"}},
        {"status.degraded", {"DEGRADED", "GIẢM CẤP", "제한 모드"}},
        {"status.error", {"ERROR", "LỖI", "오류"}},
        {"status.detail_monitoring_paste", {
            "Paste Guard active — protects Ctrl+V and Shift+Insert into external apps",
            "Đang bảo vệ Chặn dán — kiểm tra Ctrl+V và Shift+Insert vào ứng dụng ngoài",
            "붙여넣기 차단 활성 — 외부 앱의 Ctrl+V 및 Shift+Insert 보호"}},
        {"status.detail_monitoring_copy", {
            "Copy Guard active — blocks sensitive text on copy (text only, oversized files/text not blocked)",
            "Đang bảo vệ Chặn copy — chặn văn bản nhạy cảm ngay khi sao chép (chỉ chặn text, không chặn file quá lớn)",
            "복사 차단 활성 — 민감한 텍스트 복사 시 즉시 차단 (텍스트 전용, 대용량 파일 제외)"}},
        {"status.detail_paused", {
            "Monitoring is paused",
            "Giám sát đang tạm dừng",
            "모니터링이 일시 중지되었습니다"}},
        {"status.detail_degraded", {
            "Degraded / Monitor-Only: keyboard hook unavailable",
            "Giảm cấp / Chỉ theo dõi: không thể cài đặt hook bàn phím",
            "제한 모드 / 모니터링 전용: 키보드 훅을 사용할 수 없습니다"}},
        {"status.detail_error", {
            "Clipboard listener error — click Retry to restart monitoring",
            "Lỗi bộ lắng nghe clipboard — bấm Thử lại để khởi động giám sát",
            "클립보드 리스너 오류 — 다시 시도를 클릭해 모니터링을 재시작하세요"}},

        // Protection modes
        {"mode.label", {"Mode:", "Chế độ:", "모드:"}},
        {"mode.paste", {"Paste Guard", "Chặn dán (Paste)", "붙여넣기 차단"}},
        {"mode.copy", {"Copy Guard", "Chặn copy (Copy)", "복사 차단"}},
        {"switch.off", {"Off", "Tắt", "끄기"}},
        {"switch.paste", {"Paste", "Chặn dán", "붙여넣기"}},
        {"switch.copy", {"Copy", "Chặn copy", "복사 차단"}},
        {"mode.copy_notice_title", {
            "Copy Guard Mode Enabled",
            "Đã bật chế độ Chặn copy",
            "복사 차단 모드 활성화"}},
        {"mode.copy_notice_body", {
            "Copy Guard inspects and quarantines sensitive text immediately when copied (also protecting against Right-Click -> Paste).\n\nNote: Copy Guard ONLY blocks text within the configured size limit (%1 MB). Oversized text, files, and images cannot be blocked.",
            "Chế độ Chặn copy sẽ kiểm tra và tạm giữ văn bản nhạy cảm ngay lúc bạn sao chép (ngăn được cả dán bằng Chuột phải -> Paste).\n\nLưu ý: Chế độ này CHỈ chặn văn bản trong giới hạn kích thước đã cấu hình (%1 MB). Không thể chặn file, hình ảnh hoặc văn bản quá lớn.",
            "복사 차단 모드는 민감한 텍스트를 복사하는 즉시 검사하여 격리합니다 (우클릭 붙여넣기도 보호).\n\n참고: 설정된 크기 제한(%1 MB) 이내의 텍스트만 차단하며, 대용량 텍스트·파일·이미지는 차단할 수 없습니다."}},
        {"settings.protection_mode", {
            "Protection mode:",
            "Chế độ bảo vệ:",
            "보호 모드:"}},

        // Tray
        {"tray.open_dashboard", {"Open Dashboard", "Mở Bảng điều khiển", "대시보드 열기"}},
        {"tray.tooltip_off", {
            "Clipboard Security Guard — Off\nClick: Paste Guard | Double-click: Open | Right-click: Menu",
            "Clipboard Security Guard — Đang tắt\nClick: Chặn dán | Double-click: Mở app | Click phải: Menu",
            "Clipboard Security Guard — 꺼짐\n클릭: 붙여넣기 차단 | 더블클릭: 앱 열기 | 우클릭: 메뉴"}},
        {"tray.tooltip_paste", {
            "Clipboard Security Guard — Paste Guard\nClick: Copy Guard | Double-click: Open | Right-click: Menu",
            "Clipboard Security Guard — Chặn dán (Paste)\nClick: Chặn copy | Double-click: Mở app | Click phải: Menu",
            "Clipboard Security Guard — 붙여넣기 차단\n클릭: 복사 차단 | 더블클릭: 앱 열기 | 우클릭: 메뉴"}},
        {"tray.tooltip_copy", {
            "Clipboard Security Guard — Copy Guard\nClick: Turn Off | Double-click: Open | Right-click: Menu",
            "Clipboard Security Guard — Chặn copy (Copy)\nClick: Tắt | Double-click: Mở app | Click phải: Menu",
            "Clipboard Security Guard — 복사 차단\n클릭: 끄기 | 더블클릭: 앱 열기 | 우클릭: 메뉴"}},
        {"tray.tooltip_degraded", {
            "Clipboard Security Guard — Degraded (Monitor-Only)\nClick: cycle mode | Double-click: Open | Right-click: Menu",
            "Clipboard Security Guard — Giảm cấp (Chỉ theo dõi)\nClick: đổi chế độ | Double-click: Mở app | Click phải: Menu",
            "Clipboard Security Guard — 제한 모드 (모니터링 전용)\n클릭: 모드 전환 | 더블클릭: 앱 열기 | 우클릭: 메뉴"}},
        {"tray.tooltip_error", {
            "Clipboard Security Guard — Error\nClick: retry | Double-click: Open | Right-click: Menu",
            "Clipboard Security Guard — Lỗi\nClick: thử lại | Double-click: Mở app | Click phải: Menu",
            "Clipboard Security Guard — 오류\n클릭: 다시 시도 | 더블클릭: 앱 열기 | 우클릭: 메뉴"}},
        {"tray.monitoring_on", {"Monitoring: On (Pause)", "Giám sát: Bật (Tạm dừng)", "모니터링: 켜짐 (일시 중지)"}},
        {"tray.monitoring_degraded", {"Monitoring: Degraded (Pause)", "Giám sát: Giảm cấp (Tạm dừng)", "모니터링: 제한 모드 (일시 중지)"}},
        {"tray.monitoring_paused", {"Monitoring: Paused (Resume)", "Giám sát: Tạm dừng (Tiếp tục)", "모니터링: 일시 중지 (재개)"}},
        {"tray.monitoring_error", {"Monitoring: Error (Retry)", "Giám sát: Lỗi (Thử lại)", "모니터링: 오류 (다시 시도)"}},
        {"tray.recent_alert_none", {"Recent alert: None", "Cảnh báo gần đây: Không có", "최근 경고: 없음"}},
        {"tray.recent_alert_fmt", {"Recent alert: %1", "Cảnh báo gần đây: %1", "최근 경고: %1"}},
        {"tray.trusted_apps", {"Trusted Applications…", "Ứng dụng tin cậy…", "신뢰할 수 있는 앱…"}},
        {"tray.settings", {"Settings…", "Cài đặt…", "설정…"}},
        {"tray.exit", {"Exit", "Thoát", "종료"}},

        // Dashboard
        {"dash.title", {"Clipboard Security Guard — Dashboard", "Clipboard Security Guard — Bảng điều khiển", "Clipboard Security Guard — 대시보드"}},
        {"dash.pause_btn", {"Pause Monitoring", "Tạm dừng giám sát", "모니터링 일시 중지"}},
        {"dash.resume_btn", {"Resume Monitoring", "Tiếp tục giám sát", "모니터링 재개"}},
        {"dash.retry_btn", {"Retry Monitoring", "Thử lại giám sát", "모니터링 다시 시도"}},
        {"dash.card_risk", {"Current Clipboard Risk", "Mức rủi ro Clipboard hiện tại", "현재 클립보드 위험도"}},
        {"dash.card_last_analysis", {"Last Analysis (Local)", "Phân tích gần nhất (Nội bộ)", "마지막 분석 (로컬)"}},
        {"dash.card_warnings", {"Warnings Today", "Cảnh báo hôm nay", "오늘의 경고"}},
        {"dash.card_critical", {"Critical Detections Today", "Phát hiện nguy hiểm hôm nay", "오늘의 치명적 감지"}},
        {"dash.btn_trusted", {"Trusted Applications…", "Ứng dụng tin cậy…", "신뢰할 수 있는 앱…"}},
        {"dash.btn_settings", {"Settings && Rules…", "Cài đặt && Quy tắc…", "설정 및 규칙…"}},
        {"dash.btn_diag", {"Diagnostics && Local Test…", "Chẩn đoán && Kiểm tra nhanh…", "진단 및 로컬 테스트…"}},
        {"dash.recent_events", {"<b>Recent Security Events (Redacted)</b>", "<b>Sự kiện bảo mật gần đây (Đã che dữ liệu nhạy cảm)</b>", "<b>최근 보안 이벤트 (민감 정보 가림 처리됨)</b>"}},
        {"risk.safe", {"Safe", "An toàn", "안전"}},
        {"risk.safe_short", {"Safe", "An toàn", "안전"}},
        {"risk.warning", {"Warning", "Cảnh báo", "경고"}},
        {"risk.critical", {"Critical", "Nguy hiểm", "치명적"}},
        {"risk.unsupported", {"Unsupported / Too Large", "Không hỗ trợ / Quá lớn", "지원되지 않음 / 크기 초과"}},
        {"risk.unknown", {"Unknown", "Không xác định", "알 수 없음"}},

        // CopyGuard & Monitor-only notifications
        {"notif.copy_skipped_title", {
            "Copy Guard — Cannot Block This Item",
            "Chặn copy — Không thể chặn mục này",
            "복사 차단 — 이 항목은 차단할 수 없음"}},
        {"notif.copy_skipped_too_large", {
            "Copied text exceeds the configured maximum size limit and cannot be blocked in Copy Guard mode.",
            "Văn bản vừa sao chép vượt quá giới hạn kích thước đã cấu hình nên chế độ Chặn copy không thể chặn.",
            "복사한 텍스트가 설정된 최대 크기 제한을 초과하여 복사 차단 모드에서 차단할 수 없습니다."}},
        {"notif.copy_skipped_nontext", {
            "Copy Guard only inspects and blocks text. Copied files or images are not blocked.",
            "Chế độ Chặn copy chỉ kiểm tra và chặn văn bản. File hoặc hình ảnh vừa sao chép sẽ không bị chặn.",
            "복사 차단 모드는 텍스트만 검사하고 차단합니다. 복사한 파일이나 이미지는 차단되지 않습니다."}},
        {"notif.monitor_only_title", {
            "Sensitive Paste Detected (Monitor-Only)",
            "Phát hiện dán nội dung nhạy cảm (Chỉ theo dõi)",
            "민감한 붙여넣기 감지됨 (모니터링 전용)"}},
        {"notif.monitor_only_body", {
            "Enforcement hook is unavailable. Risk: %1.",
            "Hook bàn phím không khả dụng nên không thể chặn. Mức rủi ro: %1.",
            "차단 훅을 사용할 수 없습니다. 위험도: %1."}},

        // Destination fallbacks & invalidation
        {"dest.unknown_elevated", {
            "Unknown (Elevated / Access Denied)",
            "Không xác định (Ứng dụng chạy quyền Quản trị / Bị từ chối truy cập)",
            "알 수 없음 (관리자 권한 앱 / 접근 거부됨)"}},
        {"dest.unknown", {"Unknown Application", "Ứng dụng không xác định", "알 수 없는 앱"}},
        {"dest.path_uipi", {
            "Executable path inaccessible (Windows UIPI blocks synthetic paste into elevated apps).",
            "Không thể đọc đường dẫn .exe (Windows UIPI chặn can thiệp vào ứng dụng chạy quyền Administrator).",
            "실행 파일 경로에 접근할 수 없습니다 (Windows UIPI가 관리자 권한 앱 제어를 차단함)."}},
        {"dest.path_unknown", {
            "Could not resolve executable identity.",
            "Không thể xác định đường dẫn tệp thực thi.",
            "실행 파일 정보를 확인할 수 없습니다."}},
        {"confirm.invalidated_clipboard", {
            "Clipboard content changed while confirmation was pending.",
            "Nội dung Clipboard đã thay đổi trong lúc chờ xác nhận.",
            "확인 대기 중 클립보드 내용이 변경되었습니다."}},
        {"confirm.invalidated_shutdown", {
            "Application shutting down.",
            "Ứng dụng đang đóng.",
            "앱을 종료하는 중입니다."}},
        {"confirm.invalidated_superseded", {
            "Superseded by newer request.",
            "Đã bị thay thế bởi yêu cầu mới hơn.",
            "새 요청으로 대체되었습니다."}},

        // Diagnostics & Test Sandbox labels
        {"diag.status_html", {
            "<b>Status:</b> %1<br><b>Keyboard Hook:</b> %2<br><b>Database:</b> %3",
            "<b>Trạng thái:</b> %1<br><b>Hook bàn phím:</b> %2<br><b>Cơ sở dữ liệu:</b> %3",
            "<b>상태:</b> %1<br><b>키보드 훅:</b> %2<br><b>데이터베이스:</b> %3"}},
        {"diag.hook_active", {"Active (WH_KEYBOARD_LL)", "Đang hoạt động (WH_KEYBOARD_LL)", "활성 (WH_KEYBOARD_LL)"}},
        {"diag.hook_unavailable", {"Unavailable / Degraded", "Không khả dụng / Giảm cấp", "사용 불가 / 제한 모드"}},
        {"diag.out_risk", {"Risk Level", "Mức rủi ro", "위험 수준"}},
        {"diag.out_score", {"Risk Score", "Điểm rủi ro", "위험 점수"}},
        {"diag.out_findings", {"Findings", "Số phát hiện", "감지 항목 수"}},

        // Event History decision & enforcement labels
        {"dec.flagged", {"Flagged", "Đã gắn cờ", "감지됨"}},
        {"dec.cancelled", {"Cancelled", "Đã hủy", "취소됨"}},
        {"dec.approved_once", {"Allowed once", "Cho phép 1 lần", "1회 허용"}},
        {"dec.trusted_and_allowed_once", {"Trusted & Allowed", "Đã tin cậy & Cho phép", "신뢰 및 허용"}},
        {"dec.allowed_trusted", {"Allowed (Trusted)", "Cho phép (Tin cậy)", "허용됨 (신뢰 앱)"}},
        {"dec.copy_blocked", {"Copy blocked", "Đã chặn copy", "복사 차단됨"}},
        {"dec.copy_allowed_once", {"Copy allowed", "Cho phép copy", "복사 허용됨"}},
        {"dec.invalidated", {"Invalidated", "Đã hủy hiệu lực", "무효화됨"}},
        {"dec.monitor_only", {"Monitor-only", "Chỉ theo dõi", "모니터링 전용"}},
        {"dec.replay_blocked_uipi", {"Blocked by UIPI", "Bị chặn bởi UIPI", "UIPI로 차단됨"}},

        {"enf.Allowed", {"Allowed", "Cho phép", "허용"}},
        {"enf.CancelledByUser", {"Blocked / Cancelled", "Đã chặn / Hủy", "차단 / 취소됨"}},
        {"enf.ApprovedReplayed", {"Approved & Applied", "Đã duyệt & Thực thi", "승인 및 적용됨"}},
        {"enf.InvalidatedClipboardChanged", {"Clipboard changed", "Clipboard thay đổi", "클립보드 변경됨"}},
        {"enf.InvalidatedDestinationChanged", {"Window changed", "Cửa sổ thay đổi", "창 변경됨"}},
        {"enf.InvalidatedExpired", {"Expired", "Hết hạn", "만료됨"}},
        {"enf.MonitorOnlyHookUnavailable", {"Monitor-only", "Chỉ theo dõi", "모니터링 전용"}},
        {"enf.ReplayFailedUipiOrFocus", {"Replay failed (UIPI/Focus)", "Không thể dán lại (UIPI/Focus)", "재전송 실패 (UIPI/포커스)"}},

        // History
        {"hist.filter", {"Filter:", "Bộ lọc:", "필터:"}},
        {"hist.filter_all", {"All", "Tất cả", "전체"}},
        {"hist.filter_critical", {"Critical", "Nguy hiểm", "치명적"}},
        {"hist.filter_warning", {"Warning", "Cảnh báo", "경고"}},
        {"hist.filter_unknown", {"Unknown/Unsupported", "Không rõ/Không hỗ trợ", "알 수 없음/미지원"}},
        {"hist.refresh", {"Refresh", "Làm mới", "새로 고침"}},
        {"hist.clear", {"Clear History", "Xóa lịch sử", "기록 지우기"}},
        {"hist.col_time", {"Time (UTC)", "Thời gian (UTC)", "시간 (UTC)"}},
        {"hist.col_risk", {"Risk", "Mức rủi ro", "위험도"}},
        {"hist.col_score", {"Score", "Điểm", "점수"}},
        {"hist.col_dest", {"Destination", "Ứng dụng đích", "대상 앱"}},
        {"hist.col_decision", {"Decision", "Quyết định", "결정"}},
        {"hist.col_enforce", {"Enforcement", "Trạng thái chặn", "적용 상태"}},
        {"hist.col_details", {"Redacted Details", "Chi tiết (Đã che)", "세부 정보 (가림 처리)"}},
        {"hist.clear_title", {"Clear Event History", "Xóa lịch sử sự kiện", "이벤트 기록 지우기"}},
        {"hist.clear_confirm", {"Delete all recorded redacted security events?", "Xóa toàn bộ lịch sử sự kiện bảo mật đã lưu?", "저장된 모든 보안 이벤트 기록을 삭제하시겠습니까?"}},

        // Confirmation Dialog (Paste & Copy)
        {"confirm.title", {"Clipboard Security Guard — Confirm Paste", "Clipboard Security Guard — Xác nhận dán (Paste)", "Clipboard Security Guard — 붙여넣기 확인"}},
        {"confirm.copy_title", {"Clipboard Security Guard — Confirm Copy", "Clipboard Security Guard — Xác nhận sao chép (Copy)", "Clipboard Security Guard — 복사 확인"}},
        {"confirm.copy_banner_critical", {
            "CRITICAL — Sensitive text copied",
            "NGUY HIỂM — Đã chặn nội dung nhạy cảm vừa sao chép",
            "치명적 — 민감한 텍스트 복사가 차단됨"}},
        {"confirm.copy_banner_warning", {
            "WARNING — Possibly sensitive text copied",
            "CẢNH BÁO — Đã tạm giữ nội dung có thể nhạy cảm",
            "경고 — 민감할 수 있는 텍스트 복사가 격리됨"}},
        {"confirm.copy_sub_critical", {
            "Clipboard has been cleared temporarily so it cannot be pasted. Restore or keep blocked?",
            "Clipboard đã được tạm xóa để tránh dán nhầm. Chọn khôi phục lại hay chặn hoàn toàn?",
            "실수 유출을 막기 위해 클립보드를 임시로 비웠습니다. 복원할지 차단할지 선택하세요."}},
        {"confirm.copy_sub_warning", {
            "Internal or identifying information was detected. Restore to clipboard or keep blocked?",
            "Phát hiện thông tin nội bộ hoặc định danh. Chọn khôi phục lại hay tiếp tục chặn?",
            "내부 정보 또는 식별 정보가 감지되었습니다. 복원할지 차단할지 선택하세요."}},
        {"confirm.copy_src_html", {
            "<b>Source:</b> %1",
            "<b>Nguồn:</b> %1",
            "<b>원본 앱:</b> %1"}},
        {"confirm.copy_btn_allow", {"Allow && Restore to Clipboard", "Cho phép giữ trong Clipboard", "허용 및 클립보드 복원"}},
        {"confirm.copy_btn_block", {"Block && Keep Cleared", "Chặn && Xóa khỏi Clipboard", "차단 및 비우기 유지"}},
        {"confirm.banner_critical", {
            "CRITICAL — Sensitive content may be pasted",
            "NGUY HIỂM — Nội dung nhạy cảm sắp được dán",
            "치명적 — 민감한 내용이 붙여넣기될 수 있습니다"}},
        {"confirm.banner_warning", {
            "WARNING — Possibly sensitive content may be pasted",
            "CẢNH BÁO — Nội dung có thể nhạy cảm sắp được dán",
            "경고 — 민감할 수 있는 내용이 붙여넣기될 수 있습니다"}},
        {"confirm.sub_critical", {
            "Clipboard appears to contain a secret or credential. Destination is not trusted.",
            "Nội dung clipboard có dấu hiệu chứa bí mật hoặc thông tin xác thực.",
            "클립보드에 자격 증명 또는 비밀 정보가 포함되어 있는 것으로 보입니다."}},
        {"confirm.sub_warning", {
            "Clipboard appears to contain internal or identifying information.",
            "Nội dung clipboard có dấu hiệu chứa thông tin nội bộ hoặc định danh.",
            "클립보드에 내부 정보 또는 식별 정보가 포함되어 있는 것으로 보입니다."}},
        {"confirm.dest_html", {
            "<b>Source:</b> %1  →  <b>Destination:</b> %2",
            "<b>Nguồn:</b> %1  →  <b>Đích:</b> %2",
            "<b>원본:</b> %1  →  <b>대상:</b> %2"}},
        {"confirm.findings_title", {
            "<b>Findings:</b>",
            "<b>Các phát hiện:</b>",
            "<b>감지된 항목:</b>"}},
        {"confirm.countdown", {
            "One-time approval expires in %1s. Any clipboard or window change cancels this request.",
            "Xác nhận dùng 1 lần sẽ hết hạn sau %1 giây. Mọi thay đổi clipboard hoặc cửa sổ sẽ hủy yêu cầu này.",
            "일회성 승인은 %1초 후 만료됩니다. 클립보드나 창이 변경되면 요청이 취소됩니다."}},
        {"confirm.expired", {"Approval expired.", "Yêu cầu xác nhận đã hết hạn.", "승인 시간이 만료되었습니다."}},
        {"confirm.btn_allow", {"Allow this paste once", "Cho phép dán 1 lần này", "이번 한 번만 허용"}},
        {"confirm.btn_cancel", {"Cancel paste", "Hủy dán", "붙여넣기 취소"}},
        {"confirm.btn_trust", {"Trust this application…", "Tin cậy ứng dụng này…", "이 앱 신뢰하기…"}},
        {"confirm.trust_title", {"Confirm Trusted Application", "Xác nhận tin cậy ứng dụng", "신뢰할 수 있는 앱 확인"}},
        {"confirm.trust_body", {
            "Trusting \"%1\" (%2) allows flagged clipboard content to be pasted into this application without a confirmation prompt.\n\nDo you want to trust this executable and allow this paste?",
            "Khi tin cậy \"%1\" (%2), nội dung clipboard nhạy cảm sẽ được phép dán thẳng vào ứng dụng này mà không hiện hộp thoại hỏi lại.\n\nBạn có muốn tin cậy tệp thực thi này và cho phép dán không?",
            "\"%1\" (%2)을(를) 신뢰하면 민감한 클립보드 내용이 확인 창 없이 이 앱에 바로 붙여넣기됩니다.\n\n이 실행 파일을 신뢰하고 붙여넣기를 허용하시겠습니까?"}},
        {"confirm.trust_temp_warn", {
            "\n\nSECURITY WARNING: This executable is located in a writable temporary directory. Trusting temporary paths is strongly discouraged.",
            "\n\nCẢNH BÁO BẢO MẬT: Tệp thực thi nằm trong thư mục tạm (Temp). Không khuyến nghị tin cậy ứng dụng ở thư mục tạm.",
            "\n\n보안 경고: 이 실행 파일은 쓰기 가능한 임시(Temp) 폴더에 있습니다. 임시 경로의 앱을 신뢰하는 것은 권장되지 않습니다."}},

        // Settings Window
        {"settings.title", {"Clipboard Security Guard — Settings", "Clipboard Security Guard — Cài đặt", "Clipboard Security Guard — 설정"}},
        {"settings.header", {"Settings", "Cài đặt", "설정"}},
        {"settings.back_btn", {"Back to Dashboard", "Quay lại Bảng điều khiển", "대시보드로 돌아가기"}},
        {"settings.tab_general", {"General && Policy", "Chung && Chính sách", "일반 및 정책"}},
        {"settings.tab_trusted", {"Trusted Apps", "Ứng dụng tin cậy", "신뢰할 수 있는 앱"}},
        {"settings.tab_rules", {"Rules && Keywords", "Quy tắc && Từ khóa", "규칙 및 키워드"}},
        {"settings.tab_history", {"History && Retention", "Lịch sử && Lưu trữ", "기록 및 보관"}},
        {"settings.tab_diag", {"Diagnostics && Test", "Chẩn đoán && Kiểm thử", "진단 및 테스트"}},

        {"severity.warning", {"Warning", "Cảnh báo", "경고"}},
        {"severity.critical", {"Critical", "Nguy hiểm", "치명적"}},
        {"unit.seconds", {"seconds", "giây", "초"}},
        {"unit.mb", {"MB", "MB", "MB"}},
        {"unit.points", {"/ 100", "/ 100", "/ 100"}},
        {"settings.conf_severity", {"Custom keywords severity:", "Mức độ từ khóa tùy chỉnh:", "사용자 지정 키워드 심각도:"}},

        // Short rule names for checkboxes (EN / VI / KO)
        {"rule.name.SECRET_PRIVATE_KEY", {"PEM Private Key", "Khóa riêng tư PEM", "PEM 개인 키"}},
        {"rule.name.SSH_PRIVATE_KEY", {"OpenSSH Private Key", "Khóa riêng tư OpenSSH", "OpenSSH 개인 키"}},
        {"rule.name.DATABASE_CONNECTION_STRING", {"Database Connection String", "Chuỗi kết nối CSDL", "데이터베이스 연결 문자열"}},
        {"rule.name.SECRET_CLOUD_CREDENTIAL", {"Cloud Tokens (AWS, GitHub, Slack…)", "Token đám mây (AWS, GitHub, Slack…)", "클라우드 토큰 (AWS, GitHub, Slack…)"}},
        {"rule.name.SECRET_BEARER_TOKEN", {"Bearer Token", "Mã xác thực Bearer Token", "Bearer 토큰"}},
        {"rule.name.SECRET_GENERIC_API_KEY", {"API Key (sk-…, api_key=…)", "Khóa API phổ biến (sk-…)", "API 키 (sk-…, api_key=…)"}},
        {"rule.name.SECRET_PASSWORD_ASSIGNMENT", {"Password Assignment (password=…)", "Biểu thức gán mật khẩu (password=…)", "비밀번호 할당 (password=…)"}},
        {"rule.name.SECRET_JWT", {"JWT Token (3-part)", "Chuỗi mã thông báo JWT", "JWT 토큰 (3파트)"}},
        {"rule.name.PERSONAL_DATA_EMAIL", {"Email Address", "Địa chỉ Email", "이메일 주소"}},
        {"rule.name.PERSONAL_DATA_PHONE", {"Phone Number", "Số điện thoại", "전화번호"}},

        // Rule descriptions (EN / VI / KO)
        {"rule.desc.SECRET_PRIVATE_KEY", {
            "Detects PEM private key headers",
            "Phát hiện khóa riêng tư định dạng PEM (RSA, EC, PKCS8)",
            "PEM 개인 키 헤더 감지 (RSA, EC, PKCS8)"}},
        {"rule.desc.SSH_PRIVATE_KEY", {
            "Detects OpenSSH private key blocks",
            "Phát hiện khối khóa riêng tư OpenSSH",
            "OpenSSH 개인 키 블록 감지"}},
        {"rule.desc.DATABASE_CONNECTION_STRING", {
            "Detects database URIs with embedded credentials",
            "Phát hiện chuỗi kết nối cơ sở dữ liệu chứa mật khẩu",
            "자격 증명이 포함된 데이터베이스 연결 문자열 감지"}},
        {"rule.desc.SECRET_CLOUD_CREDENTIAL", {
            "Detects known cloud/SaaS token formats (AWS, GitHub, GitLab, Slack, Stripe)",
            "Phát hiện token dịch vụ đám mây (AWS, GitHub, GitLab, Slack, Stripe)",
            "클라우드/SaaS 토큰 형식 감지 (AWS, GitHub, GitLab, Slack, Stripe)"}},
        {"rule.desc.SECRET_BEARER_TOKEN", {
            "Detects Authorization Bearer tokens",
            "Phát hiện mã xác thực Authorization Bearer token",
            "Authorization Bearer 토큰 감지"}},
        {"rule.desc.SECRET_GENERIC_API_KEY", {
            "Detects common API key prefixes and high-entropy key assignments",
            "Phát hiện khóa API phổ biến (sk-...) và biến gán API key",
            "일반 API 키 접두사(sk-...) 및 고엔트로피 키 할당 감지"}},
        {"rule.desc.SECRET_PASSWORD_ASSIGNMENT", {
            "Detects context-aware password or secret assignments",
            "Phát hiện biểu thức gán mật khẩu hoặc bí mật (password=..., secret=...)",
            "비밀번호 또는 비밀 값 할당 구문 감지 (password=..., secret=...)"}},
        {"rule.desc.SECRET_JWT", {
            "Detects three-part JWT-like tokens",
            "Phát hiện chuỗi mã thông báo JWT (3 phần)",
            "3파트 JWT 형식 토큰 감지"}},
        {"rule.desc.CUSTOM_CRITICAL_PATTERN", {
            "Detects configured critical keywords, wildcards, and internal IP ranges",
            "Phát hiện từ khóa, mẫu wildcard (*) hoặc dải IP nội bộ mức Nguy hiểm",
            "설정된 치명적 키워드, 와일드카드(*) 및 내부 IP 대역 감지"}},
        {"rule.desc.CUSTOM_WARNING_PATTERN", {
            "Detects configured warning keywords, domains, paths, wildcards, and IP ranges",
            "Phát hiện từ khóa, tên miền, đường dẫn, wildcard (*) hoặc IP mức Cảnh báo",
            "설정된 경고 키워드, 도메인, 경로, 와일드카드(*) 및 IP 감지"}},
        {"rule.desc.PERSONAL_DATA_EMAIL", {
            "Detects email addresses",
            "Phát hiện địa chỉ email cá nhân / công ty",
            "이메일 주소 감지"}},
        {"rule.desc.PERSONAL_DATA_PHONE", {
            "Detects phone-like number patterns",
            "Phát hiện mẫu số điện thoại",
            "전화번호 패턴 감지"}},

        {"settings.lang_label", {"Language:", "Ngôn ngữ:", "언어:"}},
        {"settings.start_win", {"Start Clipboard Security Guard with Windows", "Khởi động cùng Windows", "Windows 시작 시 자동 실행"}},
        {"settings.start_mon", {"Start monitoring automatically on launch", "Tự động bật giám sát khi mở ứng dụng", "실행 시 자동으로 모니터링 시작"}},
        {"settings.tray_notif", {"Show tray notifications for alerts and status changes", "Hiển thị thông báo ở khay hệ thống", "트레이 알림 표시"}},
        {"settings.unknown_ext", {"Treat unknown / unresolved destinations as external (Recommended)", "Coi ứng dụng đích không xác định là ứng dụng ngoài (Khuyến nghị)", "알 수 없는 대상 앱을 외부 앱으로 처리 (권장)"}},
        {"settings.warn_action", {"Warning external paste action:", "Hành động khi dán mức Cảnh báo:", "경고 수준 외부 붙여넣기 동작:"}},
        {"settings.crit_action", {"Critical external paste action:", "Hành động khi dán mức Nguy hiểm:", "치명적 수준 외부 붙여넣기 동작:"}},
        {"settings.act_confirm", {"Confirm before paste", "Hỏi xác nhận trước khi dán", "붙여넣기 전 확인"}},
        {"settings.act_confirm_prom", {"Confirm prominently before paste", "Hỏi xác nhận nổi bật trước khi dán", "붙여넣기 전 강조 확인"}},
        {"settings.act_allow", {"Allow", "Cho phép", "허용"}},
        {"settings.ttl_label", {"One-time approval expiry:", "Thời gian chờ xác nhận (TTL):", "일회성 승인 만료 시간:"}},
        {"settings.max_text", {"Maximum analyzed text size:", "Kích thước văn bản phân tích tối đa:", "최대 분석 텍스트 크기:"}},
        {"settings.safe_max", {"Safe max score (0..N):", "Ngưỡng điểm An toàn tối đa (0..N):", "안전 최대 점수 (0..N):"}},
        {"settings.warn_max", {"Warning max score (N+1..M):", "Ngưỡng điểm Cảnh báo tối đa (N+1..M):", "경고 최대 점수 (N+1..M):"}},

        {"settings.trusted_warn", {
            "<b>Warning:</b> Trusting an application allows flagged clipboard content to be pasted into it without a confirmation prompt. Applications are matched strictly by normalized executable path, never by window title.",
            "<b>Cảnh báo:</b> Tin cậy ứng dụng cho phép dán nội dung nhạy cảm vào ứng dụng đó mà không hỏi lại. Ứng dụng được nhận diện theo đường dẫn tệp .exe chuẩn hóa, không bao giờ theo tiêu đề cửa sổ.",
            "<b>경고:</b> 앱을 신뢰하면 민감한 클립보드 내용이 확인 창 없이 붙여넣기됩니다. 앱은 창 제목이 아닌 정규화된 실행 파일(.exe) 경로로만 식별됩니다."}},
        {"settings.trusted_add", {"Add Trusted Executable…", "Thêm tệp .exe tin cậy…", "신뢰할 실행 파일 추가…"}},
        {"settings.trusted_remove", {"Remove Selected", "Xóa mục đã chọn", "선택 항목 제거"}},
        {"settings.col_enabled", {"Enabled", "Bật", "사용"}},
        {"settings.col_display", {"Display Name", "Tên hiển thị", "표시 이름"}},
        {"settings.col_exepath", {"Executable Path", "Đường dẫn .exe", "실행 파일 경로"}},
        {"settings.col_note", {"Note", "Ghi chú", "메모"}},
        {"settings.col_ruleid", {"Rule ID", "Mã quy tắc", "규칙 ID"}},
        {"settings.col_severity", {"Severity", "Mức độ", "심각도"}},
        {"settings.col_desc", {"Description", "Mô tả", "설명"}},

        {"settings.crit_section_desc", {
            "High-risk secrets, internal IPs, and critical patterns requiring prominent confirmation",
            "Bí mật quan trọng, dải IP nội bộ và mẫu nguy hiểm cần cảnh báo nổi bật",
            "강조 확인이 필요한 고위험 비밀 정보, 내부 IP 및 치명적 패턴"}},
        {"settings.crit_patterns_label", {
            "Critical keywords, internal IPs & wildcard patterns (one per line):",
            "Từ khóa, IP nội bộ & mẫu Nguy hiểm (mỗi dòng 1 mục — hỗ trợ * và CIDR):",
            "치명적 키워드, 내부 IP 및 와일드카드 패턴 (줄당 하나):"}},
        {"settings.crit_patterns_placeholder", {
            "Example: 10.1*, 192.168.1.*, 10.0.0.0/8, SECRET-KEY-*",
            "Ví dụ: 10.1*, 192.168.1.*, 10.0.0.0/8, SECRET-KEY-*",
            "예: 10.1*, 192.168.1.*, 10.0.0.0/8, SECRET-KEY-*"}},
        {"settings.warn_section_desc", {
            "Personal data and custom warning patterns requiring standard confirmation",
            "Dữ liệu cá nhân và các từ khóa / tên miền / đường dẫn nội bộ mức Cảnh báo",
            "일반 확인이 필요한 개인정보 및 사용자 지정 경고 패턴"}},
        {"settings.warn_patterns_label", {
            "Warning keywords, domains, paths, IPs & wildcards (one per line):",
            "Từ khóa, tên miền, đường dẫn, IP & mẫu Cảnh báo (mỗi dòng 1 mục — hỗ trợ *):",
            "경고 키워드, 도메인, 경로, IP 및 와일드카드 (줄당 하나):"}},
        {"settings.warn_patterns_placeholder", {
            "Example: INTERNAL ONLY, *.corp, C:\\Work\\*, 192.168.*",
            "Ví dụ: INTERNAL ONLY, *.corp, C:\\Work\\*, 192.168.*",
            "예: INTERNAL ONLY, *.corp, C:\\Work\\*, 192.168.*"}},

        {"settings.hist_enable", {"Record redacted security event history in local SQLite database", "Lưu lịch sử sự kiện đã che bí mật vào SQLite cục bộ", "가림 처리된 보안 이벤트 기록을 로컬 SQLite에 저장"}},
        {"settings.hist_retention", {"Event retention:", "Thời gian lưu lịch sử:", "기록 보관 기간:"}},
        {"settings.ret_7", {"7 days", "7 ngày", "7일"}},
        {"settings.ret_30", {"30 days (Default)", "30 ngày (Mặc định)", "30일 (기본값)"}},
        {"settings.ret_90", {"90 days", "90 ngày", "90일"}},
        {"settings.ret_0", {"Disable retention cleanup", "Không tự động xóa theo ngày", "자동 삭제 비활성화"}},
        {"settings.privacy_note", {
            "<b>Privacy guarantee:</b> Raw clipboard text, full tokens, passwords, and private keys are <b>never</b> stored in SQLite or logs.",
            "<b>Cam kết riêng tư:</b> Văn bản clipboard gốc, token đầy đủ, mật khẩu và khóa riêng tư <b>không bao giờ</b> được lưu vào SQLite hay tệp log.",
            "<b>개인정보 보호 보장:</b> 원본 클립보드 텍스트, 전체 토큰, 비밀번호 및 개인 키는 SQLite나 로그에 <b>절대</b> 저장되지 않습니다."}},
        {"settings.hist_clear_now", {"Clear Event History Now", "Xóa lịch sử sự kiện ngay", "지금 이벤트 기록 지우기"}},

        {"settings.diag_limits", {
            "<b>Known User-Mode Limitations:</b> Best-effort interception covers common keyboard paste shortcuts (Ctrl+V, Shift+Insert) for standard-user desktop apps. Right-click context menus, app Edit menus, elevated/Administrator windows (UIPI), direct clipboard API reads, and RDP sessions cannot be universally blocked.",
            "<b>Giới hạn chế độ User-Mode:</b> Cơ chế chặn hỗ trợ các phím tắt dán phổ biến (Ctrl+V, Shift+Insert) trên ứng dụng quyền người dùng thường. Menu chuột phải, menu Edit, cửa sổ chạy quyền Administrator (UIPI), đọc API clipboard trực tiếp và RDP không thể chặn tuyệt đối.",
            "<b>사용자 모드 제한 사항:</b> 일반 사용자 권한 앱의 기본 붙여넣기 단축키(Ctrl+V, Shift+Insert)를 보호합니다. 우클릭 메뉴, 편집 메뉴, 관리자 권한 창(UIPI), 직접 클립보드 API 읽기 및 RDP 세션은 완전히 차단할 수 없습니다."}},
        {"settings.diag_sandbox", {
            "<b>Local Detection Test Sandbox</b> (runs locally, never sent over network):",
            "<b>Hộp kiểm thử phát hiện cục bộ</b> (chạy 100% trên máy, không gửi ra mạng):",
            "<b>로컬 감지 테스트 샌드박스</b> (로컬에서만 실행되며 네트워크로 전송되지 않음):"}},
        {"settings.diag_placeholder", {
            "Enter sample text (e.g., password=TestValue12345 or 10.20.30.40) to test local rules…",
            "Nhập chuỗi mẫu (vd: password=TestValue12345 hoặc 10.20.30.40) để kiểm thử quy tắc…",
            "로컬 규칙을 테스트할 샘플 텍스트를 입력하세요 (예: password=TestValue12345 또는 10.20.30.40)…"}},
        {"settings.diag_run", {"Analyze Sample Text Locally", "Phân tích chuỗi mẫu cục bộ", "샘플 텍스트 로컬 분석"}},
        {"settings.save_btn", {"Save", "Lưu", "저장"}},
        {"settings.cancel_btn", {"Cancel", "Hủy", "취소"}},
        {"settings.save_failed", {"Could not persist settings to the local SQLite database.", "Không thể lưu cài đặt vào cơ sở dữ liệu SQLite cục bộ.", "로컬 SQLite 데이터베이스에 설정을 저장할 수 없습니다."}}
    };
    return kTable;
}

QPixmap renderAppPixmap(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = static_cast<qreal>(size);

    // Shield path
    QPainterPath shield;
    shield.moveTo(s * 0.50, s * 0.06);
    shield.lineTo(s * 0.89, s * 0.19);
    shield.lineTo(s * 0.84, s * 0.58);
    shield.quadTo(s * 0.78, s * 0.82, s * 0.50, s * 0.94);
    shield.quadTo(s * 0.22, s * 0.82, s * 0.16, s * 0.58);
    shield.lineTo(s * 0.11, s * 0.19);
    shield.closeSubpath();

    QLinearGradient grad(0, s * 0.06, 0, s * 0.94);
    grad.setColorAt(0.0, QColor("#1e9db3"));
    grad.setColorAt(1.0, QColor("#0d5c75"));

    p.setPen(QPen(QColor("#e8f7fa"), std::max(1.5, s * 0.045)));
    p.setBrush(grad);
    p.drawPath(shield);

    // Inner clipboard body
    const QRectF board(s * 0.31, s * 0.32, s * 0.38, s * 0.38);
    p.setPen(QPen(Qt::white, std::max(1.5, s * 0.055), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(board, s * 0.05, s * 0.05);

    // Clipboard top clip
    const QRectF clip(s * 0.41, s * 0.25, s * 0.18, s * 0.10);
    p.setBrush(Qt::white);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(clip, s * 0.03, s * 0.03);

    // Checkmark inside clipboard
    p.setPen(QPen(Qt::white, std::max(1.8, s * 0.065), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(s * 0.40, s * 0.52), QPointF(s * 0.47, s * 0.59));
    p.drawLine(QPointF(s * 0.47, s * 0.59), QPointF(s * 0.61, s * 0.44));

    return pix;
}

} // namespace

void I18n::setLanguage(AppLanguage lang) noexcept {
    g_lang.store(static_cast<int>(lang), std::memory_order_release);
}

void I18n::setLanguageCode(std::string_view code) noexcept {
    if (code == "vi") {
        setLanguage(AppLanguage::Vietnamese);
    } else if (code == "ko") {
        setLanguage(AppLanguage::Korean);
    } else {
        setLanguage(AppLanguage::English);
    }
}

AppLanguage I18n::currentLanguage() noexcept {
    return static_cast<AppLanguage>(g_lang.load(std::memory_order_acquire));
}

std::string I18n::currentLanguageCode() {
    switch (currentLanguage()) {
        case AppLanguage::Vietnamese: return "vi";
        case AppLanguage::Korean:     return "ko";
        case AppLanguage::English:    return "en";
    }
    return "en";
}

QString I18n::tr(const char* key) {
    return trKey(key, key);
}

QString I18n::trKey(std::string_view key, std::string_view fallback) {
    const auto& t = table();
    const auto it = t.find(key);
    if (it == t.end()) {
        return QString::fromUtf8(fallback.data(), static_cast<qsizetype>(fallback.size()));
    }
    switch (currentLanguage()) {
        case AppLanguage::Vietnamese: return QString::fromUtf8(it->second.vi);
        case AppLanguage::Korean:     return QString::fromUtf8(it->second.ko);
        case AppLanguage::English:    return QString::fromUtf8(it->second.en);
    }
    return QString::fromUtf8(it->second.en);
}

QIcon I18n::createAppIcon() {
    QIcon icon;
    icon.addPixmap(renderAppPixmap(16));
    icon.addPixmap(renderAppPixmap(32));
    icon.addPixmap(renderAppPixmap(48));
    icon.addPixmap(renderAppPixmap(64));
    icon.addPixmap(renderAppPixmap(128));
    return icon;
}

} // namespace csg::ui
