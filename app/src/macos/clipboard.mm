#import <AppKit/AppKit.h>
#import <ImageIO/ImageIO.h>
#include "mac.h"
#include "clipboard.h"
#include <QCoreApplication>
#include <QImage>
#include <QPointer>
#include <QScopeGuard>
#include <QUrl>

namespace {
NSString *const marker = @"io.github.paell0.Pontella.clipboard";
NSString *const concealed = @"org.nspasteboard.ConcealedType";
NSString *const transient = @"org.nspasteboard.TransientType";

QImage decodeTiff(NSData *tiff)
{
    CGImageSourceRef source = CGImageSourceCreateWithData((__bridge CFDataRef)tiff, nullptr);
    if (!source) return {};
    CGImageRef cg = CGImageSourceCreateImageAtIndex(source, 0, nullptr);
    CFRelease(source);
    if (!cg) return {};
    const auto release = qScopeGuard([&] { CGImageRelease(cg); });
    const size_t w = CGImageGetWidth(cg), h = CGImageGetHeight(cg);
    if (!w || !h || w > 16384 || h > 16384 || w * h > 100000000) return {};
    QImage image(int(w), int(h), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) return {};
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(image.bits(), w, h, 8, size_t(image.bytesPerLine()), space,
        uint32_t(kCGImageAlphaPremultipliedFirst) | uint32_t(kCGBitmapByteOrder32Little));
    if (space) CGColorSpaceRelease(space);
    if (!context) return {};
    CGContextSetBlendMode(context, kCGBlendModeCopy);
    CGContextDrawImage(context, CGRectMake(0, 0, w, h), cg);
    CGContextRelease(context);
    return image;
}

class MacClipboard final : public ClipboardBackend
{
public:
    explicit MacClipboard(NSPasteboard *board) : m_board(board)
    {
        // QClipboard wakes on activation. changeCount tracks changes without reading contents.
        connect(&m_poll, &QTimer::timeout, this, [this] { checkNow(); });
        m_poll.start(200);
    }

    void checkNow() override
    {
        const auto count = m_board.changeCount;
        if (std::exchange(m_count, count) != count) Q_EMIT changed();
    }

    void read(std::function<void(const QMimeData *)> done) override
    {
        const auto types = m_board.types;
        if ([types containsObject:marker] || !types.count) { done(nullptr); return; }
        if ([types containsObject:concealed] || [types containsObject:transient]) {
            // Tell the shared clipboard that something new was copied without reading its contents.
            QMimeData hidden;
            hidden.setData(QStringLiteral("x-kde-passwordManagerHint"), "secret");
            hidden.setData(QStringLiteral("application/x-pontella-private-revision"), QByteArray::number(m_board.changeCount));
            done(&hidden);
            return;
        }
        QMimeData m;
        if ([types containsObject:NSPasteboardTypeFileURL]) {
            QList<QUrl> urls;
            for (NSPasteboardItem *item in m_board.pasteboardItems) {
                NSString *text = [item stringForType:NSPasteboardTypeFileURL];
                if (!text) continue;
                NSURL *url = [NSURL URLWithString:text].filePathURL;
                if (url.fileURL && url.path) urls << QUrl::fromLocalFile(QString::fromNSString(url.path));
            }
            if (!urls.isEmpty()) m.setUrls(urls);
        } else if ([types containsObject:NSPasteboardTypeString]) {
            m.setText(QString::fromNSString([m_board stringForType:NSPasteboardTypeString]));
            if ([types containsObject:NSPasteboardTypeHTML]) m.setHtml(QString::fromNSString([m_board stringForType:NSPasteboardTypeHTML]));
        } else if ([types containsObject:NSPasteboardTypePNG]) {
            NSData *d = [m_board dataForType:NSPasteboardTypePNG];
            if (d && d.length <= Clipboard::MaxSize) m.setData("image/png", QByteArray::fromNSData(d));
        } else if ([types containsObject:NSPasteboardTypeTIFF]) {
            NSData *tiff = [m_board dataForType:NSPasteboardTypeTIFF];
            if (tiff && tiff.length <= Clipboard::MaxSize) {
                const auto count = m_board.changeCount;
                QPointer<MacClipboard> self(this);
                // Decode away from the UI thread. Clipboard sends a QImage from its compression worker.
                dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                    const QImage image = decodeTiff(tiff);
                    QMetaObject::invokeMethod(qApp, [self, count, image, done] {
                        // The target may have closed while decoding; the backend owns the pasteboard.
                        if (!self || self->m_board.changeCount != count) return;
                        std::unique_ptr<QMimeData> result;
                        if (!image.isNull()) {
                            result = std::make_unique<QMimeData>();
                            result->setImageData(image);
                        }
                        done(result.get());
                    }, Qt::QueuedConnection);
                });
                return;
            }
        }
        done(&m);
    }

    void set(std::unique_ptr<QMimeData> m) override
    {
        if (!m) return;
        NSMutableArray<NSPasteboardItem *> *items = [NSMutableArray array];
        if (m->hasUrls()) {
            for (const auto &url : m->urls()) {
                if (!url.isLocalFile()) continue;
                NSPasteboardItem *item = [NSPasteboardItem new];
                [item setString:url.toNSURL().absoluteString forType:NSPasteboardTypeFileURL];
                [items addObject:item];
            }
        } else {
            NSPasteboardItem *item = [NSPasteboardItem new];
            if (m->hasText()) [item setString:m->text().toNSString() forType:NSPasteboardTypeString];
            if (m->hasHtml()) [item setString:m->html().toNSString() forType:NSPasteboardTypeHTML];
            if (m->hasFormat("image/png")) [item setData:m->data("image/png").toNSData() forType:NSPasteboardTypePNG];
            if (m->data("x-kde-passwordManagerHint") == "secret") [item setData:[NSData data] forType:concealed];
            [items addObject:item];
        }
        if (!items.count) return;
        [items.firstObject setString:@"1" forType:marker];
        [m_board clearContents];
        [m_board writeObjects:items];
        m_count = m_board.changeCount;
    }
private:
    NSPasteboard *m_board;
    NSInteger m_count = m_board.changeCount;
    QTimer m_poll;
};
}

std::unique_ptr<ClipboardBackend> Mac::clipboard(NSPasteboard *board) { return std::make_unique<MacClipboard>(board); }
std::unique_ptr<ClipboardBackend> Mac::clipboard() { return clipboard(NSPasteboard.generalPasteboard); }
