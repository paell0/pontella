#pragma once
#include "actualizador.h"
#include "sesion.h"
#include <QElapsedTimer>
#include <QWidget>
#include <functional>
class Dibujo;
class Hoja;
class Mesa;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QStackedWidget;
class QVBoxLayout;

class Ventana : public QWidget
{
    Q_OBJECT
public:
    struct Fila { QWidget *caja; QLabel *texto, *detalle; QProgressBar *barra; QPushButton *boton; };
    Ventana(Identidad *yo, Red *red, const Sesion::Piezas &piezas, Actualizador *nueva = nullptr);

protected:
    void resizeEvent(QResizeEvent *) override;

private:
    enum Pagina { Inicio, Eleccion, Mensaje, Conectado };
    enum class Cara { Codigo, Peticion, Llamando, Corte, Fallo, Olvidar }; // qué acompaña al mensaje
    void hacerInicio();
    void hacerEleccion();
    void hacerMensaje();
    void hacerConectado();
    void tema(bool oscuro);
    void ordenar(); // el orden del tabulador en el inicio
    void rehacerListas();
    void inicio(const QString &aviso = {}, bool malo = false);
    void esperar(const QString &titulo, const QString &texto, const QString &sistema = {});
    void preguntarCodigo(const QString &n);
    void preguntarPeticion();
    void abierta();
    void conectados();
    void verNueva(); // la versión nueva, si la hay
    void verArchivos();
    void avisarArchivos();
    QString queHaPasado() const; // con los archivos
    void cerrada(Enlace::Fin f);
    void elegir(const QByteArray &huella); // dirección y modo
    void verMesa();
    Papel papelElegido() const;
    Modo modoElegido() const;
    void llamar(const QByteArray &huella, Papel papel, Modo modo = Modo::Extender);
    void aMano();
    static QString porque(Enlace::Fin f, const QString &nombre);
    QString nombreOtro() const;
    QString sistemaOtro() const;
    // Una página de mensaje: con quién, título, texto, código si lo hay y dos botones
    void mostrar(Cara cara, const QString &titulo, const QString &texto, const QString &si, const QString &no, const QString &sistema = {}, const QString &codigo = {});

    struct Ficha { QWidget *caja; QLabel *etiqueta, *nombre, *detalle; };
    static Ficha ficha(const QString &etiqueta, const QString &nombre, const QString &detalle);

    Identidad *m_yo;
    Red *m_red;
    QStackedWidget *m_hojas;
    QList<Hoja *> m_hoja;
    QString m_llamando, m_fallo;
    Sesion::Piezas m_piezas;
    std::unique_ptr<Sesion> m_sesion;
    // Inicio
    QWidget *m_aviso, *m_cajaCamara, *m_cajaMios, *m_cajaOtros, *m_vacio;
    QLabel *m_avisoTexto, *m_cuantosMios, *m_cuantosOtros;
    QVBoxLayout *m_mios, *m_otros;
    QComboBox *m_camara;
    QLineEdit *m_direccion;
    QPushButton *m_ir;
    Actualizador *m_nueva;
    QCheckBox *m_busca = nullptr;
    // Dirección y modo
    QByteArray m_elegido;
    QLabel *m_aQuien, *m_ultima, *m_explica;
    QRadioButton *m_dir[2], *m_modo[3];
    Mesa *m_mesa;
    QPushButton *m_conectar;
    // Mensaje
    Cara m_cara = Cara::Llamando;
    Ficha m_estado, m_este, m_otro, m_esteAbajo;
    QWidget *m_quien, *m_cajaCodigo;
    Dibujo *m_flecha, *m_triangulo;
    QLabel *m_quienNombre, *m_quienSistema, *m_emparejado, *m_antetitulo, *m_titulo, *m_texto, *m_codigo, *m_consejo;
    QProgressBar *m_barra;
    QTimer m_avance;
    QCheckBox *m_siempre;
    QPushButton *m_si, *m_no;
    std::function<void()> m_alSi;
    // Conectado
    QWidget *m_enUso, *m_usoCamara, *m_usoMicro, *m_reparto, *m_atajo, *m_teclas, *m_control;
    Ficha m_queModo, m_pantallas;
    QLabel *m_conQuien, *m_marcha, *m_textoCamara, *m_textoMicro, *m_cualCamara, *m_resumen, *m_mando, *m_comoCambiar, *m_queControl, *m_notaControl;
    QCheckBox *m_raton, *m_teclado, *m_copias;
    QLabel *m_notaCopias;
    QWidget *m_cajaArchivos;
    Fila m_version, m_espera, m_sale, m_llega, m_noticia;
    // Lo que se quitó sigue quitado si se corta sin querer y se vuelve
    struct { QByteArray con; bool raton, teclado, copias; } m_quitado{};
    Mesa *m_activos;
    QPushButton *m_pasar, *m_cortar;
    // Si se corta sin querer, quien llamó lo intenta de nuevo durante medio minuto
    static constexpr int Insiste = 30000;
    QByteArray m_ultimo;
    Papel m_ultimoPapel = Papel::Usar;
    Modo m_ultimoModo = Modo::Extender;
    QElapsedTimer m_corte;
    bool m_estabaAlla = false, m_paraSesion = false; // paraSesion: la última llamada no era para emparejar
    QTimer m_otraVez, m_calma;
    friend class Pruebas;
};
