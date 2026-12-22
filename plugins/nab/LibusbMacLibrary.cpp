/**
 * \file LibusbMacLibrary.cpp
 * \brief Доступ к USB-интерфейсам NAB на macOS через libusb.
 */
#include "LibusbKLibrary.h"

#include <libusb.h>

#include <QByteArray>
#include <QScopeGuard>

#include <algorithm>

namespace spotty {
namespace {

constexpr quint16 kVendorId = 0x28e9;
constexpr quint16 kProductId = 0x325a;

struct Context
{
    libusb_context *value = nullptr;
    Context() { libusb_init(&value); }
    ~Context()
    {
        if (value)
            libusb_exit(value);
    }
};

Context &context()
{
    static Context instance;
    return instance;
}

struct Handle
{
    libusb_device_handle *device = nullptr;
    int interfaceNumber = -1;
    unsigned int readTimeout = 5;
    unsigned int writeTimeout = 500;
};

QString stringDescriptor(libusb_device_handle *handle, quint8 index)
{
    if (!handle || !index)
        return {};
    unsigned char buffer[256] = {};
    const int size = libusb_get_string_descriptor_ascii(handle, index, buffer, sizeof(buffer));
    if (size <= 0)
        return {};
    QString value = QString::fromUtf8(reinterpret_cast<const char *>(buffer), size);
    value.remove(QChar::Null);
    return value.trimmed();
}

QString identityFor(libusb_device *device)
{
    // Путь по портам различает даже устройства с одинаковыми или пустыми серийными
    // номерами и не зависит от меняющегося при переподключении адреса на USB-шине.
    uint8_t ports[8] = {};
    const int count = libusb_get_port_numbers(device, ports, sizeof(ports));
    QString identity = QString::number(libusb_get_bus_number(device));
    for (int i = 0; i < count; ++i)
        identity += QLatin1Char('.') + QString::number(ports[i]);
    if (count <= 0)
        identity += QStringLiteral(".address%1").arg(libusb_get_device_address(device));
    return identity;
}

QList<LibusbKLibrary::InterfaceInfo> inspect(libusb_device *device,
                                             libusb_device_handle *handle,
                                             const libusb_device_descriptor &descriptor)
{
    QList<LibusbKLibrary::InterfaceInfo> result;
    libusb_config_descriptor *configuration = nullptr;
    if (libusb_get_active_config_descriptor(device, &configuration) != LIBUSB_SUCCESS)
        return result;
    const auto release = qScopeGuard([&] { libusb_free_config_descriptor(configuration); });
    for (int i = 0; i < configuration->bNumInterfaces; ++i) {
        const auto &interface = configuration->interface[i];
        for (int j = 0; j < interface.num_altsetting; ++j) {
            const auto &alternate = interface.altsetting[j];
            if (alternate.bAlternateSetting != 0)
                continue;
            LibusbKLibrary::InterfaceInfo info;
            info.identity = identityFor(device);
            info.manufacturer = stringDescriptor(handle, descriptor.iManufacturer);
            info.product = stringDescriptor(handle, descriptor.iProduct);
            info.serialNumber = stringDescriptor(handle, descriptor.iSerialNumber);
            info.interfaceName = stringDescriptor(handle, alternate.iInterface);
            info.interfaceNumber = alternate.bInterfaceNumber;
            info.usbVersion = descriptor.bcdUSB;
            info.deviceVersion = descriptor.bcdDevice;
            info.interfaceClass = alternate.bInterfaceClass;
            info.interfaceSubClass = alternate.bInterfaceSubClass;
            info.interfaceProtocol = alternate.bInterfaceProtocol;
            for (int k = 0; k < alternate.bNumEndpoints; ++k) {
                const auto &endpoint = alternate.endpoint[k];
                if ((endpoint.bmAttributes & LIBUSB_TRANSFER_TYPE_MASK)
                    != LIBUSB_TRANSFER_TYPE_BULK)
                    continue;
                LibusbKLibrary::PipeInfo pipe{endpoint.bEndpointAddress, endpoint.wMaxPacketSize};
                if (endpoint.bEndpointAddress & LIBUSB_ENDPOINT_IN)
                    info.input = pipe;
                else
                    info.output = pipe;
            }
            if (info.input.address && info.output.address)
                result.append(info);
        }
    }
    return result;
}

} // namespace

LibusbKLibrary &LibusbKLibrary::instance()
{
    static LibusbKLibrary library;
    return library;
}

bool LibusbKLibrary::isAvailable()
{
    return context().value != nullptr;
}

QList<LibusbKLibrary::InterfaceInfo> LibusbKLibrary::enumerateNabInterfaces()
{
    QList<InterfaceInfo> result;
    if (!isAvailable())
        return result;
    libusb_device **devices = nullptr;
    const ssize_t count = libusb_get_device_list(context().value, &devices);
    if (count < 0)
        return result;
    const auto release = qScopeGuard([&] { libusb_free_device_list(devices, 1); });
    for (ssize_t i = 0; i < count; ++i) {
        libusb_device_descriptor descriptor = {};
        if (libusb_get_device_descriptor(devices[i], &descriptor) != LIBUSB_SUCCESS
            || descriptor.idVendor != kVendorId || descriptor.idProduct != kProductId)
            continue;
        libusb_device_handle *handle = nullptr;
        if (libusb_open(devices[i], &handle) != LIBUSB_SUCCESS)
            continue;
        result.append(inspect(devices[i], handle, descriptor));
        libusb_close(handle);
    }
    std::sort(result.begin(), result.end(), [](const InterfaceInfo &a, const InterfaceInfo &b) {
        return a.identity == b.identity ? a.interfaceNumber < b.interfaceNumber
                                        : a.identity < b.identity;
    });
    return result;
}

bool LibusbKLibrary::open(const QString &identity, int interfaceNumber, void **handle,
                          PipeInfo *input, PipeInfo *output, QString *error)
{
    if (handle)
        *handle = nullptr;
    if (input)
        *input = {};
    if (output)
        *output = {};
    if (!isAvailable()) {
        if (error)
            *error = QStringLiteral("Could not initialize libusb");
        return false;
    }
    libusb_device **devices = nullptr;
    const ssize_t count = libusb_get_device_list(context().value, &devices);
    if (count < 0) {
        if (error)
            *error = errorText(static_cast<quint32>(count));
        return false;
    }
    const auto release = qScopeGuard([&] { libusb_free_device_list(devices, 1); });
    for (ssize_t i = 0; i < count; ++i) {
        libusb_device_descriptor descriptor = {};
        if (libusb_get_device_descriptor(devices[i], &descriptor) != LIBUSB_SUCCESS
            || descriptor.idVendor != kVendorId || descriptor.idProduct != kProductId
            || identityFor(devices[i]) != identity)
            continue;
        libusb_device_handle *deviceHandle = nullptr;
        int status = libusb_open(devices[i], &deviceHandle);
        if (status != LIBUSB_SUCCESS) {
            if (error)
                *error = errorText(static_cast<quint32>(status));
            return false;
        }
        const auto interfaces = inspect(devices[i], deviceHandle, descriptor);
        for (const auto &info : interfaces) {
            if (info.interfaceNumber != interfaceNumber)
                continue;
            status = libusb_claim_interface(deviceHandle, interfaceNumber);
            if (status != LIBUSB_SUCCESS) {
                if (error)
                    *error = errorText(static_cast<quint32>(status));
                libusb_close(deviceHandle);
                return false;
            }
            auto *opened = new Handle{deviceHandle, interfaceNumber};
            if (handle)
                *handle = opened;
            if (input)
                *input = info.input;
            if (output)
                *output = info.output;
            return true;
        }
        libusb_close(deviceHandle);
    }
    if (error)
        *error = QStringLiteral("The device or interface is no longer available");
    return false;
}

void LibusbKLibrary::close(void *handle)
{
    auto *opened = static_cast<Handle *>(handle);
    if (!opened)
        return;
    libusb_release_interface(opened->device, opened->interfaceNumber);
    libusb_close(opened->device);
    delete opened;
}

bool LibusbKLibrary::setTransferTimeout(void *handle, quint8 endpoint, int milliseconds,
                                        QString *error)
{
    Q_UNUSED(error);
    auto *opened = static_cast<Handle *>(handle);
    if (!opened)
        return false;
    auto &timeout = endpoint & LIBUSB_ENDPOINT_IN ? opened->readTimeout : opened->writeTimeout;
    timeout = static_cast<unsigned int>(qMax(1, milliseconds));
    return true;
}

LibusbKLibrary::TransferResult LibusbKLibrary::read(void *handle, quint8 endpoint, int maxBytes,
                                                    QByteArray *data)
{
    TransferResult result;
    if (data)
        data->clear();
    auto *opened = static_cast<Handle *>(handle);
    if (!opened || maxBytes <= 0)
        return result;
    QByteArray buffer(maxBytes, '\0');
    int transferred = 0;
    const int status = libusb_bulk_transfer(opened->device, endpoint,
        reinterpret_cast<unsigned char *>(buffer.data()), maxBytes, &transferred,
        opened->readTimeout);
    result.ok = status == LIBUSB_SUCCESS;
    result.errorCode = static_cast<quint32>(status);
    result.transferred = transferred;
    if (data && transferred > 0)
        *data = buffer.left(transferred);
    return result;
}

LibusbKLibrary::TransferResult LibusbKLibrary::write(void *handle, quint8 endpoint,
                                                     const QByteArray &data)
{
    TransferResult result;
    auto *opened = static_cast<Handle *>(handle);
    if (!opened)
        return result;
    int transferred = 0;
    const int status = libusb_bulk_transfer(opened->device, endpoint,
        reinterpret_cast<unsigned char *>(const_cast<char *>(data.constData())),
        static_cast<int>(data.size()), &transferred, opened->writeTimeout);
    result.ok = status == LIBUSB_SUCCESS;
    result.errorCode = static_cast<quint32>(status);
    result.transferred = transferred;
    return result;
}

bool LibusbKLibrary::isTimeoutError(quint32 errorCode)
{
    return static_cast<qint32>(errorCode) == LIBUSB_ERROR_TIMEOUT;
}

bool LibusbKLibrary::isDisconnectError(quint32 errorCode)
{
    return static_cast<qint32>(errorCode) == LIBUSB_ERROR_NO_DEVICE;
}

QString LibusbKLibrary::errorText(quint32 errorCode)
{
    return QString::fromUtf8(libusb_strerror(static_cast<libusb_error>(
        static_cast<qint32>(errorCode))));
}

} // namespace spotty
