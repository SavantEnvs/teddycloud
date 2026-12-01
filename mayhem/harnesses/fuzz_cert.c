/*
 * Certificate / key files (certs/server, certs/client, also written by
 * /api/uploadCert) -> read_certificate() in src/tls_adapter.c: der_detect()
 * and der_get_length() sniff DER vs PEM, DER is re-encoded with
 * pemEncodeFile(). The result then goes where load_cert() hands it:
 * pemImportCertificate() + x509ParseCertificateEx() and the RSA / EC private
 * key importers (as cert_load_ca() and the TLS setup do).
 */
#include "tc_common.h"
#include "tls_adapter.h"
#include "pkix/pem_import.h"
#include "pkix/x509_cert_parse.h"

/* defined in src/tls_adapter.c, not declared in a header */
error_t read_certificate(const char_t *filename, char_t **buffer, size_t *length);

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    tc_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *path = strdup(tc_write("certs/server/fuzz.der", data, size));
    char_t *pem = NULL;
    size_t pem_len = 0;
    if (read_certificate(path, &pem, &pem_len) == NO_ERROR && pem)
    {
        size_t plen = osStrlen(pem);
        size_t der_len = 0;
        if (pemImportCertificate(pem, plen, NULL, &der_len, NULL) == NO_ERROR && der_len)
        {
            uint8_t *der = osAllocMem(der_len);
            if (der && pemImportCertificate(pem, plen, der, &der_len, NULL) == NO_ERROR)
            {
                X509CertInfo *cert = osAllocMem(sizeof(X509CertInfo));
                if (cert)
                {
                    osMemset(cert, 0, sizeof(X509CertInfo));
                    x509ParseCertificateEx(der, der_len, cert, true);
                    osFreeMem(cert);
                }
            }
            osFreeMem(der);
        }
        RsaPrivateKey rsa;
        rsaInitPrivateKey(&rsa);
        pemImportRsaPrivateKey(pem, plen, NULL, &rsa);
        rsaFreePrivateKey(&rsa);
        EcPrivateKey ec;
        ecInitPrivateKey(&ec);
        pemImportEcPrivateKey(pem, plen, NULL, &ec);
        ecFreePrivateKey(&ec);
    }
    osFreeMem(pem);
    free(path);
    return 0;
}
