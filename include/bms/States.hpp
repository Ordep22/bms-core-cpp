#pragma once

#include "bms/IState.hpp"

namespace bms {
    // [1] "final": ninguém herda dos estados concretos. Por que isso ajuda o
    //     compilador? (pesquise: devirtualização)
    // [2] "override": o compilador confere a assinatura contra o IState.
    //     O que acontece se você esquecer o 'const' em getStateId()?
    // [3] Estes estados NÃO têm atributos. Todo o dado fica no CoreController
    //     (o contexto). É isso que permite o controlador guardar os três como
    //     membros e nunca usar new (Req. 8).

    class BootState final: public IState  {
        public:
            void onEntry(CoreController& context) override;
            void handleEvent(CoreController& context, SafetyEvent event) override;
            void onExit(CoreController& context) override;
            SystemState getStateId() const override;
    };

    class NominalState final: public IState  {
    public:
        void onEntry(CoreController& context) override;
        void handleEvent(CoreController& context, SafetyEvent event) override;
        void onExit(CoreController& context) override;
        SystemState getStateId() const override;
    };

    class FailsafeState final: public IState  {
    public:
        void onEntry(CoreController& context) override;
        void handleEvent(CoreController& context, SafetyEvent event) override;
        void onExit(CoreController& context) override;
        SystemState getStateId() const override;
    };




}
